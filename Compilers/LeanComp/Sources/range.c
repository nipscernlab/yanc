// ----------------------------------------------------------------------------
// the values a variable takes, and the bits they need -------------------------
// ----------------------------------------------------------------------------
// A variable that only ever holds 0 to 255 gets a register of 8 bits, read
// with zeros above: the adders and comparators it feeds lose the bits that
// are always 0 in synthesis. The range of each variable is worked out by
// running the blocks on intervals until nothing changes: a block's operations
// give the interval of each value, a jump on a comparison with a known
// interval narrows the variable on each way out (k < 256 on the way that
// stays in the loop), and a variable that keeps growing after many rounds is
// given the whole word. Only a range that starts at 0 or above narrows the
// register: a negative value would need its sign copied into every bit above.
// ----------------------------------------------------------------------------

#include "../Headers/range.h"

#include "../Headers/flow.h"
#include "../Headers/graph.h"
#include "../Headers/isa.h"
#include "../Headers/memory.h"
#include "../Headers/options.h"
#include "../Headers/processor.h"
#include "../Headers/rotate.h"
#include "../Headers/util.h"
#include "../Headers/variables.h"

#include <stdlib.h>
#include <string.h>

int *v_bits;
Iv *nd_iv;
int *a_bits;
char *a_neg;
char *v_cut;
char *v_neg;
static i64 IMIN, IMAX;

static Iv iv_full(void) {
    Iv r;
    r.lo = IMIN;
    r.hi = IMAX;
    return r;
}

Iv iv_c(i64 v) {
    Iv r;
    r.lo = v;
    r.hi = v;
    return r;
}

int iv_none(Iv a) {
    return a.lo > a.hi;
}

static Iv iv_fit(i128 lo, i128 hi) {
    Iv r;
    if (lo < IMIN || hi > IMAX) {
        return iv_full();
    }
    r.lo = (i64)lo;
    r.hi = (i64)hi;
    return r;
}

static Iv iv_join(Iv a, Iv b) {
    if (iv_none(a)) {
        return b;
    }
    if (iv_none(b)) {
        return a;
    }
    if (b.lo < a.lo) {
        a.lo = b.lo;
    }
    if (b.hi > a.hi) {
        a.hi = b.hi;
    }
    return a;
}

int iv_bits(i64 v) {
    int b = 0;
    while (v > 0) {
        b++;
        v >>= 1;
    }
    return b;
}

int w_bits(u64 v) {
    int b = 0;
    while (v) {
        b++;
        v >>= 1;
    }
    return b;
}

// the bits of a two's complement word that holds every value of a
int iv_width(Iv a) {
    return iv_bits(a.lo >= 0 ? a.hi : (a.hi > ~a.lo ? a.hi : ~a.lo)) + 1;
}

// a is the memory word or the stack's top, b the accumulator, as in fold2
Iv iv_op2(int op, Iv a, Iv b) {
    i128 c[4], lo, hi;
    int i;
    if (iv_none(a) || iv_none(b) || ula_code(op, NULL, NULL)) {
        return iv_full();
    }
    switch (op) {
    case ADD:
        return iv_fit((i128)a.lo + b.lo, (i128)a.hi + b.hi);
    case O_SUB:
        return iv_fit((i128)a.lo - b.hi, (i128)a.hi - b.lo);
    case MLT:
        c[0] = (i128)a.lo * b.lo;
        c[1] = (i128)a.lo * b.hi;
        c[2] = (i128)a.hi * b.lo;
        c[3] = (i128)a.hi * b.hi;
        lo = hi = c[0];
        for (i = 1; i < 4; i++) {
            if (c[i] < lo) {
                lo = c[i];
            }
            if (c[i] > hi) {
                hi = c[i];
            }
        }
        return iv_fit(lo, hi);
    case AND:
        if (a.lo >= 0 && b.lo >= 0) {
            return iv_fit(0, a.hi < b.hi ? a.hi : b.hi);
        }
        if (a.lo >= 0) {
            return iv_fit(0, a.hi);
        }
        if (b.lo >= 0) {
            return iv_fit(0, b.hi);
        }
        break;
    case ORR:
    case XOR:
        if (a.lo >= 0 && b.lo >= 0) {
            return iv_fit(0, ((i128)1 << iv_bits(a.hi > b.hi ? a.hi : b.hi)) - 1);
        }
        break;
    case LES:
    case GRE:
    case EQU:
    case LAN:
    case LOR:
        return iv_fit(0, 1);
    case SHR:
    case SRS: // in1 shifted right by the accumulator
        if (op == SRS && b.lo == b.hi && b.lo >= 0 && b.lo < NU) {
            return iv_fit(a.lo >> b.lo, a.hi >> b.lo);
        }
        if (a.lo >= 0) {
            return iv_fit((b.lo == b.hi && b.lo >= 0 && b.lo < NU) ? a.lo >> b.lo : 0,
                          (b.lo == b.hi && b.lo >= 0 && b.lo < NU) ? a.hi >> b.lo : a.hi);
        }
        if (b.lo == b.hi && b.lo > 0 && b.lo < NU) {
            return iv_fit(0, (i64)(MASK >> b.lo)); // SHR of a word that may be negative
        }
        break;
    case SHL:
        if (b.lo == b.hi && b.lo >= 0 && b.lo < NU) {
            return iv_fit((i128)a.lo * ((i128)1 << b.lo), (i128)a.hi * ((i128)1 << b.lo));
        }
        break;
    }
    return iv_full();
}

static Iv iv_op1(int op, Iv a) {
    if (iv_none(a) || ula_code(op, NULL, NULL)) {
        return iv_full();
    }
    switch (op) {
    case NEG:
        return iv_fit(-(i128)a.hi, -(i128)a.lo);
    case ABS:
        if (a.lo >= 0) {
            return a;
        }
        return iv_fit(0, (-(i128)a.lo > a.hi) ? -(i128)a.lo : a.hi);
    case PST:
        if (a.hi < 0) {
            return iv_c(0);
        }
        return iv_fit(a.lo > 0 ? a.lo : 0, a.hi);
    case INV:
        return iv_fit(-(i128)a.hi - 1, -(i128)a.lo - 1);
    case LIN:
        return iv_fit(0, 1);
    }
    return iv_full();
}

static int *vd, nvd; // by variable: its place among the registers (-1: not one)
static Iv *niv;      // by node, in the block being run

// the register whose value, when the block ends, is node n's (-1: none)
static int reg_of_node(int b, int n) {
    Blk *B = &blks[b];
    int e, x;
    for (e = B->e0; e < B->e1; e++) {
        if (effs[e].k == E_VARW && effs[e].live && effs[e].val == n) {
            return vd[effs[e].at];
        }
    }
    if (nodes[n].k != K_VAR) {
        return -1;
    }
    x = (int)nodes[n].val;
    for (e = B->e0; e < B->e1; e++) {
        if (effs[e].k == E_VARW && effs[e].live && effs[e].at == x) {
            return -1;
        }
    }
    return vd[x];
}

// On the way out where node c is nonzero (nz) or zero: what that says of
// the registers. Returns 0 when that way cannot be taken.
static int refine(int b, Iv *st, int c, int nz) {
    for (;;) {
        Node *N = &nodes[c];
        if (N->k == K_OP1 && N->op == LIN) {
            c = N->a;
            nz = !nz;
            continue;
        }
        if (N->k == K_OP2 && N->op == EQU && is_const(N->a, 0)) {
            c = N->b;
            nz = !nz;
            continue;
        }
        if (N->k == K_OP2 && N->op == EQU && is_const(N->b, 0)) {
            c = N->a;
            nz = !nz;
            continue;
        }
        break;
    }
    {
        Node *N = &nodes[c];
        int r;
        if (N->k == K_OP2 && (N->op == LES || N->op == GRE)) {
            // LES: in1 < acc; GRE: in1 > acc. lt: the pair (x, y) with x < y on this way, or x >= y
            int x = (N->op == LES) ? N->a : N->b, y = (N->op == LES) ? N->b : N->a;
            Iv ix = niv[x], iy = niv[y];
            if ((r = reg_of_node(b, x)) >= 0) {
                if (nz) {
                    if (iy.hi == IMIN) {
                        return 0;
                    }
                    if (iy.hi - 1 < st[r].hi) {
                        st[r].hi = iy.hi - 1;
                    }
                } // x < y
                else {
                    if (iy.lo > st[r].lo) {
                        st[r].lo = iy.lo;
                    }
                } // x >= y
                if (iv_none(st[r])) {
                    return 0;
                }
            }
            if ((r = reg_of_node(b, y)) >= 0) {
                if (nz) {
                    if (ix.lo == IMAX) {
                        return 0;
                    }
                    if (ix.lo + 1 > st[r].lo) {
                        st[r].lo = ix.lo + 1;
                    }
                } // y > x
                else {
                    if (ix.hi < st[r].hi) {
                        st[r].hi = ix.hi;
                    }
                } // y <= x
                if (iv_none(st[r])) {
                    return 0;
                }
            }
        } else if (N->k == K_OP2 && N->op == EQU) {
            if (nz) {
                if ((r = reg_of_node(b, N->a)) >= 0) {
                    if (niv[N->b].lo > st[r].lo) {
                        st[r].lo = niv[N->b].lo;
                    }
                    if (niv[N->b].hi < st[r].hi) {
                        st[r].hi = niv[N->b].hi;
                    }
                    if (iv_none(st[r])) {
                        return 0;
                    }
                }
                if ((r = reg_of_node(b, N->b)) >= 0) {
                    if (niv[N->a].lo > st[r].lo) {
                        st[r].lo = niv[N->a].lo;
                    }
                    if (niv[N->a].hi < st[r].hi) {
                        st[r].hi = niv[N->a].hi;
                    }
                    if (iv_none(st[r])) {
                        return 0;
                    }
                }
            }
        } else if ((r = reg_of_node(b, c)) >= 0) {
            if (!nz) {
                if (st[r].lo > 0 || st[r].hi < 0) {
                    return 0;
                }
                st[r] = iv_c(0);
            } else if (st[r].lo == 0) {
                st[r].lo = 1;
                if (iv_none(st[r])) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

void find_bits(void) {
    const int LIMIT = 8192; // changes of one variable at one block before it gets the whole word
    Iv *in, *out, *aiv, *g;
    int *cnt, *acnt;
    char *dirty, *seen; // by block: to run again; reached at all (its registers have ranges)
    int b, e, n, i, x, changed = 1, round = 0;

    v_bits = zalloc((size_t)NVARS * sizeof *v_bits);
    v_neg = zalloc((size_t)NVARS);
    v_cut = zalloc((size_t)NVARS);
    a_bits = zalloc(((size_t)narr + 1) * sizeof *a_bits);
    a_neg = zalloc((size_t)narr + 1);
    if (!NARROW) {
        return;
    }
    IMIN = (i64)(~0ull << (NU - 1));
    IMAX = ~IMIN;
    vd = zalloc((size_t)NVARS * sizeof *vd);
    for (x = 0; x < NVARS; x++) {
        vd[x] = is_reg(x) ? nvd++ : -1;
    }
    if (nvd == 0) {
        return;
    }
    in = zalloc((size_t)nblk * (size_t)nvd * sizeof *in);
    cnt = zalloc((size_t)nblk * (size_t)nvd * sizeof *cnt);
    out = zalloc((size_t)nvd * sizeof *out);
    g = zalloc((size_t)nvd * sizeof *g);
    aiv = zalloc(((size_t)narr + 1) * sizeof *aiv);
    acnt = zalloc(((size_t)narr + 1) * sizeof *acnt);
    niv = zalloc(((size_t)nnode + 1) * sizeof *niv);
    dirty = zalloc((size_t)nblk + 1);
    seen = zalloc((size_t)nblk + 1);
    for (i = 0; i < nblk * nvd; i++) {
        in[i].lo = 1;
        in[i].hi = 0;
    }
    for (i = 0; i < nvd; i++) {
        g[i].lo = 1;
        g[i].hi = 0;
    }
    // the reset finds the memory's contents; an array has had every word it starts with
    for (x = 0; x < NVARS; x++) {
        if (vd[x] >= 0) {
            in[vd[x]] = iv_c(sx(v_init(x)));
        }
    }
    for (i = 0; i < narr; i++) {
        int k;
        aiv[i].lo = 1;
        aiv[i].hi = 0;
        for (k = 0; k < arrs[i].size && arrs[i].base + k < MDATAS; k++) {
            aiv[i] = iv_join(aiv[i], iv_c(sx(dmem[arrs[i].base + k])));
        }
        if (n_ptr > 0 && i == narr - 1) {
            aiv[i] = iv_full(); // what a pointer reaches
        }
    }
    dirty[0] = 1;
    seen[0] = 1;
    while (changed) {
        changed = 0;
        if (++round > 4 * LIMIT) {
            free(in);
            free(cnt);
            free(out);
            free(g);
            free(aiv);
            free(acnt);
            free(niv);
            free(dirty);
            free(seen);
            return;
        } // give up: every register whole
        for (b = 0; b < nblk; b++) {
            Blk *B = &blks[b];
            Iv *I = in + (size_t)b * nvd;
            int t[2], tz[2], nt = 0, k;
            if (!B->reach || !dirty[b] || !seen[b]) {
                continue;
            }
            dirty[b] = 0;
            for (n = B->n0; n < B->n1; n++) {
                Node *N = &nodes[n];
                switch (N->k) {
                case K_CONST:
                    niv[n] = iv_c(sx(N->val));
                    break;
                case K_VAR:
                    niv[n] = (vd[N->val] >= 0) ? I[vd[N->val]] : iv_full();
                    if (iv_none(niv[n])) {
                        niv[n] = iv_full();
                    }
                    break;
                case K_ARD:
                    niv[n] = iv_none(aiv[N->arr]) ? iv_full() : aiv[N->arr];
                    break;
                case K_OP1:
                    niv[n] = iv_op1(N->op, niv[N->a]);
                    break;
                case K_OP2:
                    niv[n] = iv_op2(N->op, niv[N->a], niv[N->b]);
                    break;
                default:
                    niv[n] = iv_full();
                }
            }
            memcpy(out, I, (size_t)nvd * sizeof *out);
            for (e = B->e0; e < B->e1; e++) {
                Eff *E = &effs[e];
                Iv w;
                if (E->k == E_VARW && E->live && vd[E->at] >= 0) {
                    out[vd[E->at]] = niv[E->val];
                    g[vd[E->at]] = iv_join(g[vd[E->at]], niv[E->val]);
                } else if (E->k == E_AWR || E->k == E_BIN || E->k == E_CDB) {
                    int a = (E->k == E_AWR) ? E->at : E->arr;
                    w = (E->k == E_AWR) ? iv_join(aiv[a], niv[E->val]) : iv_full();
                    if (w.lo != aiv[a].lo || w.hi != aiv[a].hi) {
                        if (++acnt[a] > LIMIT) {
                            w = iv_full();
                        }
                        aiv[a] = w;
                        changed = 1;
                        for (k = 0; k < nblk; k++) {
                            dirty[k] = 1; // every reader runs again
                        }
                    }
                }
            }
            switch (B->term) {
            case T_FALL:
                t[nt] = B->next;
                tz[nt++] = -1;
                break;
            case T_JMP:
                t[nt] = B->target;
                tz[nt++] = -1;
                break;
            case T_COND:
                t[nt] = B->target;
                tz[nt++] = !B->condz;
                t[nt] = B->next;
                tz[nt++] = B->condz;
                break;
            case T_CALL:
                t[nt] = B->target;
                tz[nt++] = -1;
                break;
            }
            for (k = 0; k < (B->term == T_RET ? nblk : nt); k++) {
                int to, v;
                Iv *S, *st;
                if (B->term == T_RET) {
                    if (!(blks[k].reach && blks[k].term == T_CALL && blks[k].next >= 0)) {
                        continue;
                    }
                    to = thread_of(blks[k].next);
                } else {
                    if (t[k] < 0) {
                        continue;
                    }
                    to = thread_of(t[k]);
                }
                st = zalloc((size_t)nvd * sizeof *st);
                memcpy(st, out, (size_t)nvd * sizeof *st);
                if (B->term == T_COND && !refine(b, st, B->cond, tz[k])) {
                    free(st);
                    continue;
                }
                S = in + (size_t)to * nvd;
                for (v = 0; v < nvd; v++) {
                    Iv j = iv_join(S[v], st[v]);
                    if (j.lo != S[v].lo || j.hi != S[v].hi) {
                        if (++cnt[(size_t)to * nvd + v] > LIMIT) {
                            j = iv_full();
                        }
                        S[v] = j;
                        dirty[to] = 1;
                        changed = 1;
                    }
                }
                if (!seen[to]) {
                    seen[to] = 1;
                    dirty[to] = 1;
                    changed = 1;
                }
                free(st);
            }
        }
        // a reset finds the registers as the program left them
        if (!changed) {
            Iv *S = in;
            int v;
            for (b = 0; b < nblk; b++) {
                if (blks[b].reach && seen[b]) {
                    for (v = 0; v < nvd; v++) {
                        g[v] = iv_join(g[v], in[(size_t)b * nvd + v]);
                    }
                }
            }
            for (v = 0; v < nvd; v++) {
                Iv j = iv_join(S[v], g[v]);
                if (j.lo != S[v].lo || j.hi != S[v].hi) {
                    S[v] = j;
                    dirty[0] = 1;
                    changed = 1;
                }
            }
        }
    }
    for (x = 0; x < NVARS; x++) {
        Iv r;
        if (vd[x] < 0) {
            continue;
        }
        r = g[vd[x]];
        if (iv_none(r)) {
            continue;
        }
        if (r.lo >= 0) {
            if (iv_bits(r.hi) < NU) {
                v_bits[x] = iv_bits(r.hi) ? iv_bits(r.hi) : 1;
            }
        } else {
            int w = iv_bits(r.hi > ~r.lo ? r.hi : ~r.lo) + 1;
            if (w < NU) {
                v_bits[x] = w;
                v_neg[x] = 1;
            }
        }
    }
    for (i = 0; i < narr; i++) {
        Iv r = aiv[i];
        int w;
        if (iv_none(r)) {
            continue;
        }
        w = iv_width(r);
        if (r.lo >= 0) {
            w = (w > 1) ? w - 1 : 1;
        }
        if (w < NU) {
            a_bits[i] = w;
            a_neg[i] = r.lo < 0;
        }
    }
    // the base of a circular buffer wraps: only the bits of the index count
    for (i = 0; i < narr; i++) {
        if (rot_dir[i]) {
            v_bits[base_var(i)] = clog2(arrs[i].size) ? clog2(arrs[i].size) : 1;
        }
    }
    nd_iv = niv;
    free(in);
    free(cnt);
    free(out);
    free(g);
    free(aiv);
    free(acnt);
    free(dirty);
    free(seen);
}

int iv_of(int n) {
    return (nodes[n].k == K_CONST)         ? iv_width(iv_c(sx(nodes[n].val)))
           : (nd_iv && !iv_none(nd_iv[n])) ? iv_width(nd_iv[n])
                                           : NU;
}
