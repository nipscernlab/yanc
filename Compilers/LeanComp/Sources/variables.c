// ----------------------------------------------------------------------------
// a word of the memory that holds several variables ---------------------------
// ----------------------------------------------------------------------------
// The compilers put variables whose lives never meet in one word of the data
// memory (#SHARE), and a program reuses a variable for one thing after another.
// A memory gains from that; a circuit loses, since the register is as wide as
// the widest of them and every one adds to the selection of what enters it.
// Here each life becomes a register of its own: the value a block starts with
// and the value the block before it ends with are the same register where
// something reads it later, and what is never joined is apart. A word that is
// read before it is written stays whole: after a reset the program finds in it
// what the last run left.
// ----------------------------------------------------------------------------

#include "../Headers/variables.h"

#include "../Headers/flow.h"
#include "../Headers/graph.h"
#include "../Headers/isa.h"
#include "../Headers/memory.h"
#include "../Headers/options.h"
#include "../Headers/processor.h"
#include "../Headers/rotate.h"
#include "../Headers/util.h"

#include <stdlib.h>

// The variables of the circuit: the data words, a base per array, and the
// parts split_vars makes of a word (from MDATAS + narr + 2 up; v_orig: the word)
int NVARS, *v_orig;
static int *uf;

static int uf_find(int i) {
    while (uf[i] != i) {
        uf[i] = uf[uf[i]];
        i = uf[i];
    }
    return i;
}

static void uf_join(int a, int b) {
    uf[uf_find(a)] = uf_find(b);
}

// the blocks that may follow b
static int succs(int b, int *to) {
    Blk *B = &blks[b];
    int i, n = 0;
    if (B->term == T_RET) {
        for (i = 0; i < nblk; i++) {
            if (blks[i].reach && blks[i].term == T_CALL && blks[i].next >= 0) {
                to[n++] = thread_of(blks[i].next);
            }
        }
        return n;
    }
    if (B->term == T_FALL) {
        if (B->next >= 0) {
            to[n++] = thread_of(B->next);
        }
        return n;
    }
    to[n++] = thread_of(B->target);
    if (B->term == T_COND && B->next >= 0) {
        to[n++] = thread_of(B->next);
    }
    return n;
}

// What is live where: by block and by variable that has a register (sc_ix: its
// place in a row, -1: none; sc_var: back), read before a write of the block,
// written, live at the start, live at the end
int *sc_var, nsc;
static int *sc_ix;
char *lv_in, *lv_ou;
static char *lv_rd, *lv_wr;

void live_free(void) {
    free(lv_rd);
    free(lv_wr);
    free(lv_in);
    free(lv_ou);
    free(sc_ix);
    free(sc_var);
}

// the variables 0 to nx - 1 are the words that are not in an array, or, with
// split, those split_vars made as well
void live_vars(int nx, int split) {
    int *to = zalloc(((size_t)nblk + 2) * sizeof *to);
    size_t sz;
    int b, e, i, k, n, x, changed;

    sc_ix = zalloc((size_t)nx * sizeof *sc_ix);
    sc_var = zalloc((size_t)nx * sizeof *sc_var);
    nsc = 0;
    for (x = 0; x < nx; x++) {
        int o = split ? v_orig[x] : x;
        sc_ix[x] = -1;
        if (o < MDATAS && arr_of[o] < 0 && v_written[o] && v_read[o]) {
            sc_ix[x] = nsc;
            sc_var[nsc++] = x;
        }
    }
    sz = (size_t)nblk * (size_t)nsc + 1;
    lv_rd = zalloc(sz);
    lv_wr = zalloc(sz);
    lv_in = zalloc(sz);
    lv_ou = zalloc(sz);
    for (b = 0; b < nblk; b++) {
        if (!blks[b].reach) {
            continue;
        }
        for (n = blks[b].n0; n < blks[b].n1; n++) {
            if (nodes[n].need && nodes[n].k == K_VAR && (int)nodes[n].val < nx &&
                sc_ix[nodes[n].val] >= 0) {
                AT(lv_rd, b, sc_ix[nodes[n].val]) = 1;
            }
        }
        for (e = blks[b].e0; e < blks[b].e1; e++) {
            if (effs[e].k == E_VARW && effs[e].live && effs[e].at < nx && sc_ix[effs[e].at] >= 0) {
                AT(lv_wr, b, sc_ix[effs[e].at]) = 1;
            }
        }
    }
    for (changed = 1; changed;) {
        changed = 0;
        for (b = nblk - 1; b >= 0; b--) {
            if (!blks[b].reach) {
                continue;
            }
            k = succs(b, to);
            for (x = 0; x < nsc; x++) {
                char o = AT(lv_ou, b, x), j;
                for (i = 0; i < k && !o; i++) {
                    o = AT(lv_in, to[i], x);
                }
                j = AT(lv_rd, b, x) || (o && !AT(lv_wr, b, x));
                if (o != AT(lv_ou, b, x) || j != AT(lv_in, b, x)) {
                    AT(lv_ou, b, x) = o;
                    AT(lv_in, b, x) = j;
                    changed = 1;
                }
            }
        }
    }
    free(to);
}

// marks again what the blocks need, after something stopped being needed
void need_again(void) {
    int b, e, i, n;
    for (n = 0; n < nnode; n++) {
        nodes[n].need = 0;
    }
    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        for (e = B->e0; e < B->e1; e++) {
            if (effs[e].k == E_VARW && !effs[e].live) {
                continue;
            }
            if (effs[e].idx >= 0) {
                need(effs[e].idx);
            }
            need(effs[e].val);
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
    }
}

// x + (0 - y) is one subtraction: SAPHO has no instruction for it, a circuit has
void find_subs(void) {
    int n;
    for (n = 0; n < nnode; n++) {
        Node *N = &nodes[n];
        int t;
        if (N->k != K_OP2 || N->op != ADD) {
            continue;
        }
        if (nodes[N->a].k == K_OP1 && nodes[N->a].op == NEG &&
            !(nodes[N->b].k == K_OP1 && nodes[N->b].op == NEG)) {
            t = N->a;
            N->a = N->b;
            N->b = t;
        }
        if (nodes[N->b].k == K_OP1 && nodes[N->b].op == NEG) {
            N->op = O_SUB;
            N->b = nodes[N->b].a;
        }
    }
    need_again();
}

void split_vars(void) {
    int *to = zalloc(((size_t)nblk + 2) * sizeof *to), *id = zalloc(2 * (size_t)nblk * sizeof *id);
    int b, e, i, k, n, x, c, again = 1;

    while (again) {
        again = 0;
        live_vars(MDATAS, 0);
        // a value nobody reads later is not written, nor what only it needed
        for (b = 0; b < nblk; b++) {
            if (blks[b].reach) {
                for (e = blks[b].e0; e < blks[b].e1; e++) {
                    if (effs[e].k == E_VARW && effs[e].live && effs[e].at < MDATAS &&
                        !AT(lv_ou, b, sc_ix[effs[e].at])) {
                        effs[e].live = 0;
                        again = 1;
                    }
                }
            }
        }
        if (!again) {
            break;
        }
        live_free();
        need_again();
    }

    NVARS = MDATAS + narr + 2;
    v_orig = zalloc((size_t)NVARS * sizeof *v_orig);
    for (x = 0; x < NVARS; x++) {
        v_orig[x] = x;
    }
    uf = zalloc(2 * (size_t)nblk * sizeof *uf);
    for (c = 0; c < nsc && NARROW; c++) {
        int parts = 0;
        x = sc_var[c];
        if (AT(lv_in, 0, c)) {
            continue;
        }
        for (i = 0; i < 2 * nblk; i++) {
            uf[i] = i;
            id[i] = -1;
        } // 2b: the start of block b; 2b+1: its end
        for (b = 0; b < nblk; b++) {
            if (!blks[b].reach) {
                continue;
            }
            if (!AT(lv_wr, b, c)) {
                uf_join(2 * b, 2 * b + 1);
            }
            k = succs(b, to);
            for (i = 0; i < k; i++) {
                if (AT(lv_in, to[i], c)) {
                    uf_join(2 * b + 1, 2 * to[i]);
                }
            }
        }
        for (b = 0; b < nblk; b++) {
            if (!blks[b].reach) {
                continue;
            }
            for (n = blks[b].n0; n < blks[b].n1; n++) {
                if (nodes[n].k == K_VAR && (int)nodes[n].val == x && nodes[n].need) {
                    int u = uf_find(2 * b);
                    if (id[u] < 0) {
                        id[u] = parts++ ? NVARS + parts - 2 : x;
                    }
                    nodes[n].val = (u64)id[u];
                }
            }
            for (e = blks[b].e0; e < blks[b].e1; e++) {
                if (effs[e].k == E_VARW && effs[e].at == x && effs[e].live) {
                    int u = uf_find(2 * b + 1);
                    if (id[u] < 0) {
                        id[u] = parts++ ? NVARS + parts - 2 : x;
                    }
                    effs[e].at = id[u];
                }
            }
        }
        if (parts < 2) {
            continue;
        }
        v_orig = xgrow(v_orig, (size_t)(NVARS + parts) * sizeof *v_orig);
        for (i = 1; i < parts; i++) {
            v_orig[NVARS++] = x;
        }
    }
    free(to);
    free(id);
    free(uf);
    live_free();
}

// a variable that has a register, and what the memory has in it at the start
int is_reg(int x) {
    int o = v_orig[x];
    if (o < 0) {
        return 0; // joined to another
    }
    return (o < MDATAS) ? (arr_of[o] < 0 && v_written[o] && v_read[o])
                        : (o - MDATAS < narr && rot_dir[o - MDATAS]);
}

u64 v_init(int x) {
    return (x < MDATAS) ? dmem[x] : 0;
}
