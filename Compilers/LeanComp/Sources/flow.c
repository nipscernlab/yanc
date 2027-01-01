// ----------------------------------------------------------------------------
// what goes from block to block: the accumulator and the stack ----------------
// ----------------------------------------------------------------------------

#include "../Headers/flow.h"

#include "../Headers/blocks.h"
#include "../Headers/graph.h"
#include "../Headers/memory.h"
#include "../Headers/util.h"

#include <stdlib.h>

int has_acc, has_stk, has_ret;

int thread_of(int b) {
    int guard = 0;
    while (blks[b].thread >= 0 && blks[b].thread != b && guard++ < nblk) {
        b = blks[b].thread;
    }
    return b;
}

void need(int n) {
    while (n >= 0 && !nodes[n].need) {
        nodes[n].need = 1;
        if (nodes[n].b >= 0) {
            need(nodes[n].b);
        }
        n = nodes[n].a;
    }
}

void analyse(void) {
    int b, e, i, changed = 1;

    has_acc = has_stk = has_ret = 0;

    // the accumulator is live at a block's start when the block reads it
    // before writing it, or passes it on to one that does
    for (b = 0; b < nblk; b++) {
        blks[b].live_in = blks[b].accin >= 0;
    }
    while (changed) {
        changed = 0;
        for (b = nblk - 1; b >= 0; b--) {
            Blk *B = &blks[b];
            int out = 0, in;
            switch (B->term) {
            case T_FALL:
                out = B->next >= 0 && blks[B->next].live_in;
                break;
            case T_JMP:
                out = blks[B->target].live_in;
                break;
            case T_COND:
                out = blks[B->target].live_in || (B->next >= 0 && blks[B->next].live_in);
                break;
            case T_CALL:
                out = blks[B->target].live_in;
                break;
            case T_RET: // any block after a call
                for (i = 0; i < nblk; i++) {
                    if (blks[i].term == T_CALL && blks[i].next >= 0 && blks[blks[i].next].live_in) {
                        out = 1;
                    }
                }
                break;
            }
            in = B->accin >= 0 || (out && B->accout == -2);
            if (out != B->live_out || in != B->live_in) {
                B->live_out = out;
                B->live_in = in;
                changed = 1;
            }
        }
    }
    for (b = 0; b < nblk; b++) {
        if (blks[b].live_in) {
            has_acc = 1;
        }
        if (blks[b].npop || blks[b].npush) {
            has_stk = 1;
        }
        if (blks[b].term == T_CALL || blks[b].term == T_RET) {
            has_ret = 1;
        }
    }

    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        int any = 0;
        for (e = B->e0; e < B->e1; e++) {
            Eff *E = &effs[e];
            if (E->k == E_VARW) {
                // the block's last write of a variable something reads
                int later = 0, f;
                for (f = e + 1; f < B->e1; f++) {
                    if (effs[f].k == E_VARW && effs[f].at == E->at) {
                        later = 1;
                    }
                }
                E->live = !later && v_read[E->at] &&
                          !(nodes[E->val].k == K_VAR && (int)nodes[E->val].val == E->at);
                if (E->live) {
                    need(E->val);
                    any = 1;
                }
            } else {
                if (E->idx >= 0) {
                    need(E->idx);
                }
                need(E->val);
                any = 1;
            }
        }
        if (B->cond >= 0) {
            need(B->cond);
        }
        if (B->live_out && B->accout >= 0) {
            need(B->accout);
        }
        for (i = 0; i < B->npush; i++) {
            need(B->push[i]);
        }
        // a block that only goes somewhere else: the jumps to it go there
        B->thread = -1;
        if (B->e1 > B->e0 && !any) {
            for (e = B->e0; e < B->e1; e++) {
                if (effs[e].k != E_VARW) {
                    any = 1;
                }
            }
        }
        if (!any && B->npop == 0 && B->npush == 0 &&
            (B->accout == -2 || B->accout == B->accin || !B->live_out)) {
            if (B->term == T_JMP && B->target != b) {
                B->thread = B->target;
            }
            if (B->term == T_FALL && B->next >= 0) {
                B->thread = B->next;
            }
        }
    }
    // block 0 keeps its state: the reset goes there
    blks[0].thread = -1;
    // what nothing reaches any more
    for (b = 0; b < nblk; b++) {
        blks[b].reach = 0;
    }
    {
        int *work = zalloc((size_t)nblk * sizeof *work), nw = 0;
        blks[0].reach = 1;
        work[nw++] = 0;
        while (nw > 0) {
            Blk *B = &blks[work[--nw]];
            int t[2], k;
            t[0] = (B->term == T_FALL) ? B->next : (B->term == T_RET) ? -1 : B->target;
            t[1] = (B->term == T_COND || B->term == T_CALL) ? B->next : -1;
            for (k = 0; k < 2; k++) {
                if (t[k] >= 0) {
                    int d = thread_of(t[k]);
                    if (!blks[d].reach) {
                        blks[d].reach = 1;
                        work[nw++] = d;
                    }
                }
            }
        }
        free(work);
    }
}

// the variable the last write of which, in block b, is node n, when b does
// not read what the variable had before (-1: none)
static int param_of(int b, int n) {
    Blk *B = &blks[b];
    int e, m;
    for (e = B->e0; e < B->e1; e++) {
        if (effs[e].k != E_VARW || !effs[e].live || effs[e].val != n) {
            continue;
        }
        for (m = B->n0; m < B->n1; m++) {
            if (nodes[m].k == K_VAR && (int)nodes[m].val == effs[e].at) {
                break;
            }
        }
        if (m == B->n1) {
            return effs[e].at;
        }
    }
    return -1;
}

// Finds the functions whose first block only calls reach, and which of its
// words every caller pushes in the block that calls. Returns how many
// arguments go straight to their parameters: the blocks are then run again.
int find_params(void) {
    char *other = zalloc((size_t)nblk + 1); // reached by something that is not a call
    int *callers = zalloc((size_t)nblk * sizeof *callers),
        *least = zalloc((size_t)nblk * sizeof *least);
    int b, f, n, p, found = 0;

    par_x = zalloc((size_t)nblk * sizeof *par_x);
    par_n = zalloc((size_t)nblk * sizeof *par_n);
    par_acc = zalloc((size_t)nblk * sizeof *par_acc);
    par_of = zalloc((size_t)nblk * sizeof *par_of);
    other[0] = 1;
    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        par_acc[b] = par_of[b] = -1;
        if (!B->reach) {
            continue;
        }
        if (B->term == T_JMP || B->term == T_COND) {
            other[thread_of(B->target)] = 1;
        }
        if (B->term != T_JMP && B->term != T_RET && B->next >= 0) {
            other[thread_of(B->next)] = 1;
        }
        if (B->term == T_CALL) {
            f = thread_of(B->target);
            if (!callers[f]++ || B->npush < least[f]) {
                least[f] = B->npush;
            }
        }
    }
    for (f = 0; f < nblk; f++) {
        Blk *F = &blks[f];
        int any = 0;
        if (!F->reach || other[f] || !callers[f]) {
            continue;
        }
        par_n[f] = (F->npop < least[f]) ? F->npop : least[f];
        par_x[f] = zalloc((size_t)(par_n[f] + 1) * sizeof **par_x);
        for (p = 0; p < par_n[f]; p++) {
            par_x[f][p] = -1;
        }
        for (n = F->n0; n < F->n1; n++) {
            if (nodes[n].k == K_STKIN && (p = (int)nodes[n].val) < par_n[f] &&
                (par_x[f][p] = param_of(f, n)) >= 0) {
                any++;
            }
        }
        if (F->accin >= 0 && (par_acc[f] = param_of(f, F->accin)) >= 0) {
            any++;
        }
        if (any) {
            for (b = 0; b < nblk; b++) {
                if (blks[b].reach && blks[b].term == T_CALL && thread_of(blks[b].target) == f) {
                    par_of[b] = f;
                }
            }
        }
        found += any;
    }
    free(other);
    free(callers);
    free(least);
    return found;
}

// How many words the stack has at the start of each block. When every block
// always starts with the same number (no recursive function, and each function
// called with as much on the stack), a word of the stack is a register the
// circuit names, sk<k>, and there is no pointer.
int *sk_at;
int sk_fixed, sk_max;
static int *sk_fn, *sk_ret; // by block: the function it is in (its first block); by function: the
                            // words when it returns
static int sk_ch;

static int sk_set(int b, int d, int f) {
    if (b < 0) {
        return 1;
    }
    b = thread_of(b);
    if (sk_at[b] < 0) {
        sk_at[b] = d;
        sk_fn[b] = f;
        sk_ch = 1;
        return 1;
    }
    return sk_at[b] == d && sk_fn[b] == f;
}

void find_depth(void) {
    int b, ok = 1;
    sk_at = zalloc((size_t)nblk * sizeof *sk_at);
    sk_fn = zalloc((size_t)nblk * sizeof *sk_fn);
    sk_ret = zalloc((size_t)nblk * sizeof *sk_ret);
    for (b = 0; b < nblk; b++) {
        sk_at[b] = sk_fn[b] = sk_ret[b] = -1;
    }
    sk_at[0] = 0;
    sk_fn[0] = 0;
    sk_ch = 1;
    sk_max = 0;
    while (ok && sk_ch) {
        sk_ch = 0;
        for (b = 0; ok && b < nblk; b++) {
            Blk *B = &blks[b];
            int d, f = sk_fn[b];
            if (!B->reach || sk_at[b] < 0) {
                continue;
            }
            if (sk_at[b] < B->npop) {
                ok = 0;
                break;
            }
            d = sk_at[b] - B->npop + B->npush;
            if (d > sk_max) {
                sk_max = d;
            }
            switch (B->term) {
            case T_FALL:
                ok = sk_set(B->next, d, f);
                break;
            case T_JMP:
                ok = sk_set(B->target, d, f);
                break;
            case T_COND:
                ok = sk_set(B->target, d, f) && sk_set(B->next, d, f);
                break;
            case T_CALL: {
                int g = thread_of(B->target);
                ok = sk_set(g, d, g) && (sk_ret[g] < 0 || sk_set(B->next, sk_ret[g], f));
                break;
            }
            case T_RET:
                if (sk_ret[f] < 0) {
                    sk_ret[f] = d;
                    sk_ch = 1;
                } else {
                    ok = sk_ret[f] == d;
                }
                break;
            }
        }
    }
    for (b = 0; b < nblk; b++) {
        if (blks[b].reach && sk_at[b] < 0) {
            ok = 0;
        }
    }
    sk_fixed = ok;
    free(sk_fn);
    free(sk_ret);
}
