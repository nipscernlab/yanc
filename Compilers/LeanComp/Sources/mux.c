// ----------------------------------------------------------------------------
// what the states share: the selections and the registers ---------------------
// ----------------------------------------------------------------------------

#include "../Headers/mux.h"

#include "../Headers/flow.h"
#include "../Headers/graph.h"
#include "../Headers/isa.h"
#include "../Headers/narrow.h"
#include "../Headers/options.h"
#include "../Headers/processor.h"
#include "../Headers/range.h"
#include "../Headers/schedule.h"
#include "../Headers/util.h"
#include "../Headers/verilog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// --size: a block that only gives registers constants takes no state: the
// blocks that go to it do its work as they leave
char *absorbed;

void find_absorbed(void) {
    int b, e, k;
    absorbed = zalloc((size_t)nblk + 1);
    if (!SIZE) {
        return;
    }
    for (b = 1; b < nblk; b++) {
        Blk *B = &blks[b];
        int ok = B->reach && B->nsteps == 1 && (B->term == T_FALL || B->term == T_JMP) &&
                 !B->npush && !B->npop && !(B->live_out && B->accout >= 0 && B->accout != B->accin);
        for (e = B->e0; ok && e < B->e1; e++) {
            if (effs[e].k != E_VARW || (effs[e].live && nodes[effs[e].val].k != K_CONST)) {
                ok = 0;
            }
        }
        absorbed[b] = (char)ok;
    }
    absorbed[thread_of(0)] = 0;
    for (b = 0; b < nblk; b++) { // a call and a return go to a state
        if (!blks[b].reach || blks[b].term != T_CALL) {
            continue;
        }
        absorbed[thread_of(blks[b].target)] = 0;
        if (blks[b].next >= 0) {
            absorbed[thread_of(blks[b].next)] = 0;
        }
    }
    for (b = 0; b < nblk; b++) { // a loop of them keeps one
        int at = b;
        for (k = 0; k <= nblk && absorbed[at]; k++) {
            at = thread_of(blks[at].term == T_JMP ? blks[at].target : blks[at].next);
        }
        if (absorbed[at]) {
            absorbed[b] = 0;
        }
    }
}

// the change to state t at the end of state from
void go_to(int t, int from) {
    if (!SIZE || t != from + 1) {
        P("        st <= %d'd%d;\n", STW, t);
    }
}

// a word that is only another's wire goes by that one's name
static const char *plain(int n, int step) {
    Node *N = &nodes[n];
    const char *t = ref(n, step);
    if (t[0] != 'n' || !N->need) {
        return t;
    }
    if (N->k == K_OP2 && N->op == MLT) {
        return "mul_p";
    }
    if (add_shared(n)) {
        return "add_p";
    }
    return t;
}

// bits hi to lo of node n in a step, taken from where they are: a shift by a
// constant and the sign that follows it are wires
static void bits_of(int n, int step, int hi, int lo, char *t, size_t size) {
    Node *N = &nodes[n];
    if (N->k == K_OP2 && N->step == step && nodes[N->b].k == K_CONST && nodes[N->b].val < (u64)NU) {
        int k = (int)nodes[N->b].val;
        if ((N->op == SHR || N->op == SRS) && hi + k < NU) {
            bits_of(N->a, step, hi + k, lo + k, t, size);
            return;
        }
        if (N->op == SHL && lo >= k) {
            bits_of(N->a, step, hi - k, lo - k, t, size);
            return;
        }
        if (N->op == SHL && hi >= k) {
            char u[CAP - 32];
            bits_of(N->a, step, hi - k, 0, u, sizeof u);
            snprintf(t, size, "{%s, %d'd0}", u, k - lo);
            return;
        }
        if (N->op == SHL) {
            snprintf(t, size, "%d'd0", hi - lo + 1);
            return;
        }
    }
    if (N->k == K_CONST) {
        int w = hi - lo + 1;
        snprintf(t, size, "%d'h%llx", w,
                 (unsigned long long)((N->val >> lo) & (w >= 64 ? ~0ull : (1ull << w) - 1)));
        return;
    }
    snprintf(t, size, "%s[%d:%d]", plain(n, step), hi, lo);
}

// the low w bits of node n
const char *low_bits(int n, int step, int w) {
    static char t[4][CAP];
    static int k;
    k = (k + 1) & 3;
    if (SIZE && nodes[n].k != K_CONST) {
        bits_of(n, step, w - 1, 0, t[k], CAP);
    } else {
        snprintf(t[k], CAP, "%s[%d:0]", ref(n, step), w - 1);
    }
    return t[k];
}

// the register of effect e takes its value
void put_var(int e, int s) {
    Eff *E = &effs[e];
    int w = v_bits[E->at];
    if (w <= 0 || w >= NU) {
        P("        v%d <= %s;\n", E->at, ref(E->val, s));
    } else if (nodes[E->val].k == K_CONST) {
        P("        r%d <= %d'h%llx;\n", E->at, w,
          (unsigned long long)(nodes[E->val].val & ((1ull << w) - 1)));
    } else {
        P("        r%d <= %s;\n", E->at, low_bits(E->val, s, w));
    }
}

// --size: the bits of the register of the output ports, with the sign
int out_width(void) {
    int e, w = 1;
    if (!SIZE || !NARROW) {
        return NU;
    }
    for (e = 0; e < neff; e++) {
        if (effs[e].k == E_BOT) {
            return NU;
        }
        if (effs[e].k == E_OUT && op_width(effs[e].val, NU) > w) {
            w = op_width(effs[e].val, NU);
        }
    }
    return w;
}

// what the state from does as it leaves for block b
void leave_to(int b, int from) {
    int e;
    b = thread_of(b);
    while (absorbed[b]) {
        for (e = blks[b].e0; e < blks[b].e1; e++) {
            if (effs[e].k == E_VARW && effs[e].live) {
                put_var(e, 0);
            }
        }
        b = thread_of(blks[b].term == T_JMP ? blks[b].target : blks[b].next);
    }
    go_to(state_of(b, 0), from);
}

// closes what a state that waits does once the wait is over
const char *wait_end(int waits) {
    return !waits ? "" : SIZE ? "        end else st <= st;\n" : "        end\n";
}

static int site_ord(const void *a, const void *b) {
    return ((const Site *)a)->st - ((const Site *)b)->st;
}

static void mux_leaf(Site *s, int which, int addr_bits) {
    int n = (which == M_N2) ? s->n2 : s->n1;
    if (which == M_ONE) {
        if (s->burst == 2) {
            P("bt%d", s->e);
        } else {
            P(s->burst ? "b_act" : "1'b1");
        }
        return;
    }
    if (n == N_CADW) {
        if (addr_bits) {
            P("cade_dado_%d[%d:0]", effs[s->e].at, addr_bits - 1);
        } else {
            P("cade_dado_%d", effs[s->e].at);
        }
        return;
    }
    if (n == N_BPTR) {
        if (addr_bits) {
            P("b_ptr[%d:0]", addr_bits - 1);
        } else {
            P("b_ptr");
        }
        return;
    }
    if (n == N_IN) {
        if (addr_bits) {
            P("in_sig[%d:0]", addr_bits - 1);
        } else {
            P("in_sig");
        }
        return;
    }
    if (which == M_CODE) {
        P("6'd%d", s->n1);
        return;
    }
    if (which == M_CIN) {
        P(s->inv ? "1'b1" : "1'b0");
        return;
    }
    if (which == M_N2 && s->inv) {
        P("~");
    }
    if (n < 0) {
        P("%s", lit(0));
    } else if (addr_bits && nodes[n].k == K_CONST) {
        P("%d'd%llu", addr_bits, (unsigned long long)(nodes[n].val & ((1ull << addr_bits) - 1)));
    } else if (addr_bits) {
        P("%s", low_bits(n, s->step, addr_bits));
    } else {
        P("%s", SIZE ? plain(n, s->step) : ref(n, s->step));
    }
}

int BPW, BCW;

// the pointer has the bits of an address; the count, when every burst's is a
// number, those of the largest and a sign
void burst_bits(void) {
    int b, e, var = 0;
    i64 most = 0;
    BPW = 1;
    for (b = 0; b < nblk; b++) {
        if (!blks[b].reach) {
            continue;
        }
        for (e = blks[b].e0; e < blks[b].e1; e++) {
            if (effs[e].k < E_BOT) {
                continue;
            }
            if (abits(effs[e].arr) > BPW) {
                BPW = abits(effs[e].arr);
            }
            if (nodes[effs[e].val].k != K_CONST) {
                var = 1;
            } else if (sx(nodes[effs[e].val].val) > most) {
                most = sx(nodes[effs[e].val].val);
            } else if (sx(nodes[effs[e].val].val) < 0) {
                var = 1;
            }
        }
    }
    BCW = (var || !NARROW || iv_bits(most) + 1 > NU) ? NU : iv_bits(most) + 1;
    if (!NARROW) {
        BPW = NU;
    }
}

int mux_n;

static void mux_terms(Site *s, int i, int j, int w, int which, int addr_bits) {
    int k;
    for (k = i; k < j; k++) {
        if (k > i) {
            P(" | ");
        }
        if (which == M_ONE && !s[k].burst) {
            P("(st == %d'd%d)", STW, s[k].st);
            continue;
        }
        if (w == 1) {
            P("((st == %d'd%d) & ", STW, s[k].st);
        } else {
            P("({%d{st == %d'd%d}} & ", w, STW, s[k].st);
        }
        mux_leaf(&s[k], which, addr_bits);
        P(")");
    }
}

// --size: the operands of what the states share. Nothing reads them in the
// other states, so they need no zero there; the states that give the same word
// are one entry, and the entries are chosen by their number, not by the state.
static void mux_words(const char *lhs, Site *s, int ns, int which, int addr_bits) {
    char (*v)[CAP] = zalloc((size_t)ns * sizeof *v);
    int *g = zalloc((size_t)ns * sizeof *g), *cnt = zalloc((size_t)ns * sizeof *cnt),
        *at = zalloc((size_t)ns * sizeof *at);
    int i, j, k, ng = 0, bits;
    for (i = 0; i < ns; i++) {
        char t[CAP];
        t[0] = 0;
        cap = t;
        mux_leaf(&s[i], which, addr_bits);
        cap = NULL;
        for (j = 0; j < ng; j++) {
            if (!strcmp(v[j], t)) {
                break;
            }
        }
        if (j == ng) {
            strcpy(v[ng++], t);
        }
        g[i] = j;
        cnt[j]++;
    }
    for (j = 0; j < ng; j++) { // at: the number of each entry, the one of most states 0
        at[j] = 0;
        for (k = 0; k < ng; k++) {
            if (cnt[k] > cnt[j] || (cnt[k] == cnt[j] && k < j)) {
                at[j]++;
            }
        }
    }
    bits = clog2(ng);
    if (ng > 1) {
        P("wire [%d:0] %s_s;\n", bits - 1, lhs);
        for (k = 0; k < bits; k++) {
            int any = 0;
            P("assign %s_s[%d] = ", lhs, k);
            for (i = 0; i < ns; i++) {
                if ((at[g[i]] >> k) & 1) {
                    P("%s(st == %d'd%d)", any ? " | " : "", STW, s[i].st);
                    any = 1;
                }
            }
            P(";\n");
        }
    }
    P("assign %s = ", lhs);
    for (k = 1; k < ng; k++) {
        for (j = 0; j < ng; j++) {
            if (at[j] == k) {
                P("(%s_s == %d'd%d) ? %s : ", lhs, bits, k, v[j]);
            }
        }
    }
    for (j = 0; j < ng; j++) {
        if (at[j] == 0) {
            P("%s;\n", v[j]);
        }
    }
    free(v);
    free(g);
    free(cnt);
    free(at);
}

// "assign <lhs> = <pre>(the value of the state);" for the ns sites of s, w bits wide
void mux(const char *lhs, const char *pre, int w, Site *s, int ns, int which, int addr_bits) {
    enum { CH = 12 };
    int i, first, count;
    for (i = 0; i < ns; i++) {
        s[i].st = blks[s[i].blk].s0 + s[i].step;
    }
    qsort(s, (size_t)ns, sizeof *s, site_ord);
    if (ns == 0) {
        P("assign %s = %s%d'd0;\n", lhs, pre, w);
        return;
    }
    if (SIZE && (which == M_N1 || which == M_N2)) {
        mux_words(lhs, s, ns, which, addr_bits);
        return;
    }
    if (ns <= CH) {
        P("assign %s = %s(", lhs, pre);
        mux_terms(s, 0, ns, w, which, addr_bits);
        P(");\n");
        return;
    }
    first = mux_n;
    for (i = 0; i < ns; i += CH) {
        P("wire [%d:0] mg%d = ", w - 1, mux_n++);
        mux_terms(s, i, (i + CH < ns) ? i + CH : ns, w, which, addr_bits);
        P(";\n");
    }
    count = mux_n - first;
    while (count > CH) { // the groups, a dozen to a wire, until a dozen are left
        int nfirst = mux_n, k;
        for (i = 0; i < count; i += CH) {
            P("wire [%d:0] mg%d = ", w - 1, mux_n++);
            for (k = i; k < i + CH && k < count; k++) {
                P("%smg%d", k > i ? " | " : "", first + k);
            }
            P(";\n");
        }
        first = nfirst;
        count = mux_n - nfirst;
    }
    P("assign %s = %s(", lhs, pre);
    for (i = 0; i < count; i++) {
        P("%smg%d", i ? " | " : "", first + i);
    }
    P(");\n");
}

int site_cmp(Site *a, int na, int blk, int step, int n1) {
    int i;
    for (i = 0; i < na; i++) {
        if (a[i].blk == blk && a[i].step == step && a[i].n1 == n1) {
            return 1;
        }
    }
    return 0;
}

// The multiplier's operands, the wider one on its side A, and the bits each
// side needs: those of the widest operand any product puts there
int MAW, MBW, AAW;

void mul_order(int n, int *a, int *b) {
    int w = (nodes[n].op == MLH || !nd_bits || nd_bits[n] <= 0) ? NU : nd_bits[n];
    *a = nodes[n].a;
    *b = nodes[n].b;
    if (op_width(*a, w) < op_width(*b, w)) {
        *a = nodes[n].b;
        *b = nodes[n].a;
    }
}

// the other half of a product already seen in the same step
int mul_seen(int b, int n) {
    int i;
    for (i = blks[b].n0; i < n; i++) {
        if (nodes[i].need && nodes[i].k == K_OP2 && (nodes[i].op == MLT || nodes[i].op == MLH) &&
            nodes[i].step == nodes[n].step) {
            return 1;
        }
    }
    return 0;
}

void mul_widths(void) {
    int b, n;
    MAW = MBW = 1;
    for (b = 0; b < nblk; b++) {
        if (!blks[b].reach) {
            continue;
        }
        for (n = blks[b].n0; n < blks[b].n1; n++) {
            int x, y, w;
            if (!nodes[n].need || nodes[n].k != K_OP2 ||
                (nodes[n].op != MLT && nodes[n].op != MLH)) {
                continue;
            }
            w = (nodes[n].op == MLH || !nd_bits || nd_bits[n] <= 0) ? NU : nd_bits[n];
            mul_order(n, &x, &y);
            if (op_width(x, w) > MAW) {
                MAW = op_width(x, w);
            }
            if (op_width(y, w) > MBW) {
                MBW = op_width(y, w);
            }
        }
    }
    if (has_mlh || !NARROW) {
        MAW = MBW = NU;
    }
}

enum {
    TEMP_SLACK = 1
}; // --size: two values share a register when their sizes differ by this at most

int n_temps, n_vars, n_arr_used, n_arr_bits;

// the bits a register needs for node n: those something reads, or those of its
// values. *sg: the top one is the sign, and fills the word above
static int node_bits(int n, int *sg) {
    int w = (nd_bits && nd_bits[n] > 0) ? nd_bits[n] : NU;
    *sg = 0;
    if (nd_iv && !iv_none(nd_iv[n]) && w > 0) {
        int k = iv_width(nd_iv[n]);
        if (nd_iv[n].lo >= 0) {
            if (k - 1 < w) {
                w = (k > 1) ? k - 1 : 1;
            }
        } else if (k < w) {
            w = k;
            *sg = 1;
        }
    }
    return w;
}

// The values that cross a step share registers: one is free again after the
// last step that reads it, and a block's values are all read inside the block
void share_temps(void) {
    int b, n, r, cap = 0, *busy = NULL; // busy[r]: the last step register r is read in this block
    n_temps = 0;
    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        int s, i, w, sg;
        if (!B->reach) {
            continue;
        }
        for (r = 0; r < n_temps; r++) {
            busy[r] = -1;
        }
        for (s = 0; s < B->nsteps; s++) {
            for (n = B->n0; n < B->n1; n++) {
                Node *N = &nodes[n];
                if (!N->temp || N->step != s) {
                    continue;
                }
                w = node_bits(n, &sg);
                for (r = n_temps, i = 0; i < n_temps; i++) {
                    if (busy[i] > s) {
                        continue;
                    }
                    if (!SIZE) {
                        r = i;
                        break;
                    } // --size: the free one nearest in size, or one more
                    if (sg != t_sg[i] || abs(t_bits[i] - w) > TEMP_SLACK) {
                        continue;
                    }
                    if (r == n_temps || abs(t_bits[i] - w) < abs(t_bits[r] - w)) {
                        r = i;
                    }
                }
                if (r == n_temps) {
                    if (n_temps == cap) {
                        cap = cap ? 2 * cap : 16;
                        busy = xgrow(busy, (size_t)cap * sizeof *busy);
                    }
                    t_bits = xgrow(t_bits, ((size_t)n_temps + 1) * sizeof *t_bits);
                    t_bits[n_temps] = 1;
                    t_sg = xgrow(t_sg, (size_t)n_temps + 1);
                    t_sg[n_temps] = (char)sg;
                    n_temps++;
                }
                if (sg && !t_sg[r]) {
                    t_bits[r]++;
                    t_sg[r] = 1;
                } // what it had from 0 up needs a sign of 0
                else if (!sg && t_sg[r]) {
                    w++;
                }
                if (w > t_bits[r]) {
                    t_bits[r] = w;
                }
                if (t_bits[r] > NU) {
                    t_bits[r] = NU;
                }
                N->treg = r;
                busy[r] = N->last;
            }
        }
    }
    free(busy);
}
