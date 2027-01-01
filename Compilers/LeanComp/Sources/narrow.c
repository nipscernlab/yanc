// ----------------------------------------------------------------------------
// the bits something reads, and what that saves -------------------------------
// ----------------------------------------------------------------------------

#include "../Headers/narrow.h"

#include "../Headers/flow.h"
#include "../Headers/graph.h"
#include "../Headers/isa.h"
#include "../Headers/memory.h"
#include "../Headers/processor.h"
#include "../Headers/range.h"
#include "../Headers/util.h"
#include "../Headers/variables.h"

#include <stdlib.h>

// How many bits of a node, from bit 0 up, something reads: an index reads
// those of its array's address, a sum, a product or a shift left pass on to
// their operands what is read of them, everything else reads whole words. A
// variable that is only ever an address then has a register of that size,
// whatever values it takes.
int *nd_bits;
int *sk_bits;
int *t_bits;
char *t_sg;

// --size: a wide sum is written as base + A x B wherever one of its sides is a
// product or a word shifted by a constant: a shift is a product by a power of
// two, and a subtraction of it one by its negative. The multiplier is there
// already, and the adder then takes the product alone on that side, with no
// selection of a whole word. It stays within what one DSP block multiplies.
enum { MUL_MAX = 27 };

void fuse_sums(void) {
    int b, n, any = 0, side, total = nnode, made = 0, *uses;
    if (!nd_iv) {
        return;
    }
    for (n = 0; n < nnode; n++) {
        if (nodes[n].need && nodes[n].k == K_OP2 && nodes[n].op == MLT) {
            any = 1;
        }
    }
    if (!any) {
        return; // no product: no multiplier for the sums alone
    }
    uses = zalloc((size_t)nnode * sizeof *uses);
    for (n = 0; n < nnode; n++) {
        if (nodes[n].need) {
            if (nodes[n].a >= 0) {
                uses[nodes[n].a]++;
            }
            if (nodes[n].b >= 0) {
                uses[nodes[n].b]++;
            }
        }
    }
    for (n = 0; n < neff; n++) {
        if (effs[n].k != E_VARW || effs[n].live) {
            if (effs[n].val >= 0) {
                uses[effs[n].val]++;
            }
            if (effs[n].idx >= 0) {
                uses[effs[n].idx]++;
            }
        }
    }
    for (b = 0; b < nblk; b++) {
        if (blks[b].cond >= 0) {
            uses[blks[b].cond]++;
        }
        if (blks[b].accout >= 0) {
            uses[blks[b].accout]++;
        }
        for (n = 0; n < blks[b].npush; n++) {
            uses[blks[b].push[n]]++;
        }
    }
    nd_iv =
        xgrow(nd_iv, (size_t)(2 * total + 1) * sizeof *nd_iv); // a constant more by sum, at most
    for (n = 0; n < total; n++) {
        Node *N = &nodes[n];
        if (!N->need || N->k != K_OP2 || (N->op != ADD && N->op != O_SUB) || iv_of(n) < 16) {
            continue;
        }
        for (side = 1; side >= (N->op == ADD ? 0 : 1); side--) {
            int y = side ? N->b : N->a, x, k, neg = (N->op == O_SUB);
            if (nodes[y].k != K_OP2 || nodes[y].op != SHL || nodes[nodes[y].b].k != K_CONST ||
                uses[y] != 1) {
                continue;
            }
            x = nodes[y].a;
            if (nodes[nodes[y].b].val >= (u64)MUL_MAX) {
                continue;
            }
            k = (int)nodes[nodes[y].b].val;
            if (nodes[x].k == K_OP2 && nodes[x].op == MLT) { // (p x q) << k is p x (q << k)
                int p = nodes[x].a, q = nodes[x].b;
                if (neg || uses[x] != 1) {
                    continue;
                }
                if (iv_of(p) < iv_of(q)) {
                    int t = p;
                    p = q;
                    q = t;
                }
                if (iv_of(p) > MUL_MAX || iv_of(q) + k > MUL_MAX) {
                    continue;
                }
                nodes[x].op = SHL;
                nodes[x].a = q;
                nodes[x].b = nodes[y].b;
                nodes[y].op = MLT;
                nodes[y].a = p;
                nodes[y].b = x;
                nd_iv[x] = iv_op2(SHL, nd_iv[q], iv_c(k));
                break;
            }
            if (iv_of(x) > MUL_MAX || k + 2 > MUL_MAX) {
                continue;
            }
            {
                u64 w = neg ? wd(-((i128)1 << k)) : 1ull << k;
                int c = new_node(K_CONST, 0, -1, -1, w, -1, 0);
                if (c >= total + made) {
                    made++;
                }
                nd_iv[c] = iv_c(sx(w));
                nodes[y].op = MLT;
                nodes[y].b = c;
                if (neg) {
                    nodes[n].op = ADD;
                    nd_iv[y] = iv_op2(MLT, nd_iv[x], nd_iv[c]);
                }
            }
            break;
        }
    }
    free(uses);
    need_again();
}

static void rd_bits(int n, int w) {
    if (n >= 0 && w > nd_bits[n]) {
        nd_bits[n] = (w > NU) ? NU : w;
    }
}

int abits(int a) {
    return clog2(arrs[a].size) ? clog2(arrs[a].size) : 1;
}

void find_reads(void) {
    int *vr = zalloc((size_t)NVARS * sizeof *vr);      // by variable
    int *ar = zalloc(((size_t)narr + 1) * sizeof *ar); // by array
    int b, e, i, n, x, changed = 1;

    nd_bits = zalloc(((size_t)nnode + 1) * sizeof *nd_bits);
    sk_bits = zalloc(((size_t)sk_max + 1) * sizeof *sk_bits);
    while (changed) {
        changed = 0;
        for (b = 0; b < nblk; b++) {
            Blk *B = &blks[b];
            if (!B->reach) {
                continue;
            }
            for (e = B->e0; e < B->e1; e++) {
                Eff *E = &effs[e];
                if (E->k == E_VARW) {
                    if (E->live) {
                        rd_bits(E->val, vr[E->at]);
                    }
                    continue;
                }
                rd_bits(E->idx, (E->k == E_AWR) ? abits(E->at) : NU);
                rd_bits(E->val, (E->k == E_AWR) ? ar[E->at] : NU);
                if ((E->k == E_BOT || E->k == E_TMB) && ar[E->arr] < NU) {
                    ar[E->arr] = NU;
                    changed = 1;
                }
            }
            rd_bits(B->cond, NU);
            if (B->live_out) {
                rd_bits(B->accout, NU);
            }
            for (i = 0; i < B->npush; i++) {
                rd_bits(B->push[i], sk_fixed ? sk_bits[sk_at[b] - B->npop + i] : NU);
            }
            for (n = B->n1 - 1; n >= B->n0; n--) { // a node comes after its operands
                Node *N = &nodes[n];
                int w = nd_bits[n], ka = NU, kb = NU;
                if (!N->need || w == 0) {
                    continue;
                }
                if (N->k == K_VAR) {
                    if (w > vr[N->val]) {
                        vr[N->val] = w;
                        changed = 1;
                    }
                    continue;
                }
                if (N->k == K_STKIN && sk_fixed) {
                    x = sk_at[b] - 1 - (int)N->val;
                    if (w > sk_bits[x]) {
                        sk_bits[x] = w;
                        changed = 1;
                    }
                    continue;
                }
                if (N->k == K_ARD) {
                    rd_bits(N->a, abits(N->arr));
                    if (w > ar[N->arr]) {
                        ar[N->arr] = w;
                        changed = 1;
                    }
                    continue;
                }
                if (N->k == K_OP1) {
                    rd_bits(N->a, (N->op == NEG || N->op == INV) ? w : NU);
                    continue;
                }
                if (N->k != K_OP2) {
                    continue;
                }
                switch (N->op) {
                case ADD:
                case O_SUB:
                case MLT:
                case ORR:
                case XOR:
                    ka = kb = w;
                    break;
                case AND:
                    ka = kb = w;
                    if (nodes[N->b].k == K_CONST && w_bits(nodes[N->b].val) < ka) {
                        ka = w_bits(nodes[N->b].val);
                    }
                    if (nodes[N->a].k == K_CONST && w_bits(nodes[N->a].val) < kb) {
                        kb = w_bits(nodes[N->a].val);
                    }
                    break;
                case SHL:
                    if (nodes[N->b].k == K_CONST) {
                        ka = (nodes[N->b].val < (u64)w) ? w - (int)nodes[N->b].val : 0;
                    } else {
                        ka = w;
                    }
                    break;
                case SHR:
                case SRS:
                    if (nodes[N->b].k == K_CONST && nodes[N->b].val < (u64)NU) {
                        ka = w + (int)nodes[N->b].val;
                    }
                    break;
                }
                rd_bits(N->a, ka);
                rd_bits(N->b, kb);
            }
        }
    }
    for (x = 0; x < NVARS; x++) {
        if (vr[x] > 0 && vr[x] < NU && (v_bits[x] == 0 || vr[x] < v_bits[x])) {
            v_bits[x] = vr[x];
            v_neg[x] = 0;
            v_cut[x] = 1;
        }
    }
    for (x = 0; x < narr; x++) {
        if (ar[x] > 0 && ar[x] < NU && (a_bits[x] == 0 || ar[x] < a_bits[x])) {
            a_bits[x] = ar[x];
            a_neg[x] = 0;
        }
    }
    free(vr);
    free(ar);
}

// Registers whose lives never meet become one again, once their sizes are
// known: those of the same size, so that none is wider for it. What the
// states write to them and compute from them is then written and computed in
// one place. Two are apart when both are live at one block's start, or at its
// end; inside a block the schedule writes a register after its last reader.

void join_vars(void) {
    int *to, *ord, i, j, b, n, e, x, y, z;
    char *clash;
    live_vars(NVARS, 1);
    to = zalloc((size_t)NVARS * sizeof *to);
    ord = zalloc((size_t)(nsc + 1) * sizeof *ord);
    clash = zalloc((size_t)nsc * (size_t)nsc + 1);
    for (b = 0; b < nblk; b++) {
        if (!blks[b].reach) {
            continue;
        }
        for (i = 0; i < nsc; i++) {
            int in = AT(lv_in, b, i), ou = AT(lv_ou, b, i);
            if (in | ou) {
                for (j = 0; j < nsc; j++) {
                    if ((in && AT(lv_in, b, j)) || (ou && AT(lv_ou, b, j))) {
                        clash[(size_t)i * nsc + j] = 1;
                    }
                }
            }
        }
    }
    for (x = 0; x < NVARS; x++) {
        to[x] = x;
    }
    for (i = 0; i < nsc; i++) {
        ord[i] = i;
    }
    for (i = 1; i < nsc; i++) { // the widest first
        for (j = i; j > 0; j--) {
            int p = v_bits[sc_var[ord[j]]], q = v_bits[sc_var[ord[j - 1]]], t;
            if ((p ? p : NU) <= (q ? q : NU)) {
                break;
            }
            t = ord[j];
            ord[j] = ord[j - 1];
            ord[j - 1] = t;
        }
    }
    for (i = 0; i < nsc; i++) {
        x = ord[i];
        if (AT(lv_in, 0, x) || to[sc_var[x]] != sc_var[x]) {
            continue;
        }
        for (j = i + 1; j < nsc; j++) {
            int wx, wy;
            y = ord[j];
            if (AT(lv_in, 0, y) || to[sc_var[y]] != sc_var[y] || clash[(size_t)x * nsc + y]) {
                continue;
            }
            wx = v_bits[sc_var[x]] ? v_bits[sc_var[x]] : NU;
            wy = v_bits[sc_var[y]] ? v_bits[sc_var[y]] : NU;
            if (wx != wy || (wx < NU && v_neg[sc_var[x]] != v_neg[sc_var[y]])) {
                continue;
            }
            to[sc_var[y]] = sc_var[x];
            if (wy < NU && v_cut[sc_var[y]]) {
                v_cut[sc_var[x]] = 1;
            }
            for (z = 0; z < nsc; z++) {
                if (clash[(size_t)y * nsc + z]) {
                    clash[(size_t)x * nsc + z] = clash[(size_t)z * nsc + x] = 1;
                }
            }
        }
    }
    for (n = 0; n < nnode; n++) {
        if (nodes[n].k == K_VAR && nodes[n].val < (u64)NVARS) {
            nodes[n].val = (u64)to[nodes[n].val];
        }
    }
    for (e = 0; e < neff; e++) {
        if (effs[e].k == E_VARW) {
            effs[e].at = to[effs[e].at];
        }
    }
    for (x = 0; x < NVARS; x++) {
        if (to[x] != x) {
            v_orig[x] = -1;
        }
    }
    free(to);
    free(ord);
    free(clash);
    live_free();
}

int aw_of(int a) {
    return (a_bits && a_bits[a] > 0) ? a_bits[a] : NU;
}

// the bits of node n as a two's complement operand of a product of which something reads the w
// lowest
int op_width(int n, int w) {
    int k = NU;
    if (nodes[n].k == K_CONST) {
        k = iv_width(iv_c(sx(nodes[n].val)));
    } else if (nd_iv && !iv_none(nd_iv[n])) {
        k = iv_width(nd_iv[n]);
    }
    return (k < w) ? k : w;
}
