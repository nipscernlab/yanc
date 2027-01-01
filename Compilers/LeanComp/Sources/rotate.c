// ----------------------------------------------------------------------------
// the delay line as a circular buffer -----------------------------------------
// ----------------------------------------------------------------------------

#include "../Headers/rotate.h"

#include "../Headers/graph.h"
#include "../Headers/isa.h"
#include "../Headers/memory.h"
#include "../Headers/options.h"
#include "../Headers/processor.h"
#include "../Headers/util.h"

#include <stdlib.h>

// A delay line as a circular buffer (docs/design/lean-circuit.md). An array
// the program shifts whole by one word, x[k] = x[k-1] from the last word
// down to the second, is not moved: a base register moves instead, and every
// access to the array adds the base to its index. The loop that shifted it
// becomes one step. By array: the direction the base moves (0: the array is
// as the program has it); by block: the array that block shifted (-1: none),
// the loop's variable, the value the loop leaves in it and the block after.
int *rot_dir, *rot_arr, *rot_k, *rot_exit;
u64 *rot_final;
int n_rot;

// a variable that is not in the data memory: the base of array a
int base_var(int a) {
    return MDATAS + a;
}

// the value of node n when variable k holds kv; 0 when it depends on anything else
static int ev(int n, int k, u64 kv, u64 *out) {
    Node *N = &nodes[n];
    u64 a, b;
    switch (N->k) {
    case K_CONST:
        *out = N->val;
        return 1;
    case K_VAR:
        if ((int)N->val != k) {
            return 0;
        }
        *out = kv;
        return 1;
    case K_OP1:
        if (ula_code(N->op, NULL, NULL) || !ev(N->a, k, kv, &a)) {
            return 0;
        }
        *out = fold1(N->op, a);
        return 1;
    case K_OP2:
        if (ula_code(N->op, NULL, NULL) || !ev(N->a, k, kv, &a) || !ev(N->b, k, kv, &b)) {
            return 0;
        }
        *out = fold2(N->op, a, b);
        return 1;
    }
    return 0;
}

// The value variable k has when block L starts, if it is one constant
// whichever way the program gets there (L's own jump back to itself aside):
// each block passes on the constant it leaves in k, or the one it found.
static int const_at(int L, int k, u64 *out) {
    enum { TOP, CONST, BOTTOM };
    int *is = zalloc((size_t)nblk * sizeof *is), *os = zalloc((size_t)nblk * sizeof *os);
    u64 *iv = zalloc((size_t)nblk * sizeof *iv), *ov = zalloc((size_t)nblk * sizeof *ov);
    int b, e, j, changed = 1, rounds = 0, ok;
    while (changed && rounds++ < 3 * nblk + 8) {
        changed = 0;
        for (b = 0; b < nblk; b++) {
            is[b] = TOP;
        }
        is[0] = CONST;
        iv[0] = (k < MDATAS) ? dmem[k] : 0; // the reset: what the memory starts with
        for (b = 0; b < nblk; b++) {
            Blk *B = &blks[b];
            int t[2], nt = 0, all_ret = 0;
            if (os[b] == TOP) {
                continue;
            }
            switch (B->term) {
            case T_FALL:
                t[nt++] = B->next;
                break;
            case T_JMP:
                t[nt++] = B->target;
                break;
            case T_COND:
                t[nt++] = B->target;
                t[nt++] = B->next;
                break;
            case T_CALL:
                t[nt++] = B->target;
                break;
            case T_RET:
                all_ret = 1;
                break;
            }
            for (j = 0; j < nblk; j++) {
                int to = 0, q;
                if (all_ret) {
                    to = j > 0 && blks[j - 1].term == T_CALL && blks[j - 1].next == j;
                }
                for (q = 0; q < nt; q++) {
                    if (t[q] == j) {
                        to = 1;
                    }
                }
                if (!to || (b == L && j == L)) {
                    continue;
                }
                if (is[j] == TOP) {
                    is[j] = os[b];
                    iv[j] = ov[b];
                } else if (is[j] == CONST && (os[b] != CONST || ov[b] != iv[j])) {
                    is[j] = BOTTOM;
                }
            }
        }
        for (b = 0; b < nblk; b++) {
            int ns = is[b];
            u64 nv = iv[b];
            for (e = blks[b].e0; e < blks[b].e1; e++) {
                if (effs[e].k == E_VARW && effs[e].at == k) {
                    if (nodes[effs[e].val].k == K_CONST) {
                        ns = CONST;
                        nv = nodes[effs[e].val].val;
                    } else {
                        ns = BOTTOM;
                    }
                }
            }
            if (ns != os[b] || (ns == CONST && nv != ov[b])) {
                os[b] = ns;
                ov[b] = nv;
                changed = 1;
            }
        }
    }
    ok = !changed && is[L] == CONST;
    if (ok) {
        *out = iv[L];
    }
    free(is);
    free(os);
    free(iv);
    free(ov);
    return ok;
}

// Finds the loops that shift an array whole by one word. Such a loop is one
// block that jumps back to itself and does nothing but x[i] = x[j] and the
// update of its variable; it is RUN here, from the constant its variable
// starts with, and has to do exactly x[n-1] = x[n-2], ..., x[1] = x[0] (or
// x[0] = x[1], ..., x[n-2] = x[n-1]) and leave. The word the shift does not
// fill (x[0], or x[n-1]) holds the old first word in the program and the old
// last one in the circular buffer: the block after the loop has to write it
// before reading the array. Anything else and the array stays as it is.
void find_rot(void) {
    int b, e, i;
    rot_dir = zalloc(((size_t)narr + 1) * sizeof *rot_dir);
    rot_arr = zalloc((size_t)nblk * sizeof *rot_arr);
    rot_k = zalloc((size_t)nblk * sizeof *rot_k);
    rot_exit = zalloc((size_t)nblk * sizeof *rot_exit);
    rot_final = zalloc((size_t)nblk * sizeof *rot_final);
    for (b = 0; b < nblk; b++) {
        rot_arr[b] = -1;
    }
    if (!ROTATE) {
        return;
    }
    for (b = 0; b < nblk; b++) {
        Blk *L = &blks[b], *X;
        int ex, aw = -1, kaddr = -1, kw = -1, x, n, sgn = 0, pairs = 0, ok = 1, left = 0,
                first = -1;
        u64 kv, di, si, nk, cv;
        if (!L->reach || L->term != T_COND) {
            continue;
        }
        if (L->target == b && L->next != b) {
            ex = L->next;
        } else if (L->next == b && L->target != b) {
            ex = L->target;
        } else {
            continue;
        }
        if (ex < 0 || L->npop || L->npush || L->accin >= 0 || blks[ex].live_in) {
            continue;
        }
        for (e = L->e0; e < L->e1; e++) {
            Eff *E = &effs[e];
            if (E->k == E_AWR) {
                if (aw >= 0) {
                    ok = 0;
                }
                aw = e;
            } else if (E->k == E_VARW) {
                if (kaddr >= 0 && kaddr != E->at) {
                    ok = 0;
                }
                kaddr = E->at;
                kw = e;
            } else {
                ok = 0;
            }
        }
        if (!ok || aw < 0 || kaddr < 0) {
            continue;
        }
        x = effs[aw].at;
        n = arrs[x].size;
        if (rot_dir[x] || (n_ptr > 0 && x == narr - 1) || n < 2 || (n & (n - 1))) {
            continue;
        }
        if (nodes[effs[aw].val].k != K_ARD || nodes[effs[aw].val].arr != x ||
            nodes[effs[aw].val].ver != 0) {
            continue;
        }
        for (e = 0; e < neff; e++) {
            if (effs[e].k >= E_BOT && effs[e].arr == x) {
                ok = 0; // a burst walks the array itself
            }
        }
        if (!ok || !const_at(b, kaddr, &kv)) {
            continue;
        }
        for (i = 0; i < n + 2 && ok && !left; i++) {
            int stay;
            if (!ev(effs[aw].idx, kaddr, kv, &di) || !ev(nodes[effs[aw].val].a, kaddr, kv, &si) ||
                !ev(effs[kw].val, kaddr, kv, &nk) || !ev(L->cond, kaddr, kv, &cv)) {
                ok = 0;
                break;
            }
            if (i == 0) {
                sgn = (di == (u64)n - 1 && si == di - 1) ? -1 : (di == 0 && si == 1) ? 1 : 0;
            }
            if (!sgn || (sgn < 0 && (di != (u64)(n - 1 - i) || si != di - 1)) ||
                (sgn > 0 && (di != (u64)i || si != di + 1))) {
                ok = 0;
                break;
            }
            pairs++;
            stay = (((cv == 0) ? 1 : 0) == L->condz) ? (L->target == b) : (L->next == b);
            kv = nk;
            if (!stay) {
                left = 1;
            }
        }
        if (!ok || !left || pairs != n - 1) {
            continue;
        }
        X = &blks[ex];
        for (e = X->e0; e < X->e1; e++) {
            if (effs[e].k == E_AWR && effs[e].at == x) {
                first = e;
                break;
            }
        }
        if (first < 0 || nodes[effs[first].idx].k != K_CONST ||
            nodes[effs[first].idx].val != (u64)(sgn < 0 ? 0 : n - 1)) {
            continue;
        }
        for (i = X->n0; i < X->n1; i++) {
            if (nodes[i].need && nodes[i].k == K_ARD && nodes[i].arr == x && nodes[i].ver == 0) {
                ok = 0;
            }
        }
        if (!ok) {
            continue;
        }
        rot_dir[x] = sgn;
        rot_arr[b] = x;
        rot_k[b] = kaddr;
        rot_final[b] = kv;
        rot_exit[b] = ex;
        n_rot++;
    }
}
