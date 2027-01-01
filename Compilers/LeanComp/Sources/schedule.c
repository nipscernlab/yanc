// ----------------------------------------------------------------------------
// step 4: the steps of a block ------------------------------------------------
// ----------------------------------------------------------------------------

#include "../Headers/schedule.h"

#include "../Headers/graph.h"
#include "../Headers/isa.h"
#include "../Headers/memory.h"
#include "../Headers/narrow.h"
#include "../Headers/options.h"
#include "../Headers/processor.h"
#include "../Headers/range.h"
#include "../Headers/util.h"

double unit_cost;

typedef struct {
    int arr, step, idx;
} Port;

static Port *rports;
static int nrport, crport; // the array reads of the block being scheduled

typedef struct {
    int step, a, b;
} Mul;

static Mul *mul_steps;
static int nmul, cmul;                        // the steps its products take, and of what
static int *sch_lastw, *sch_maxr, *sch_stamp; // by array, in the block being scheduled
int has_mul, has_mlh, has_burst;
static int *ula_steps, nula, cula; // the steps SAPHO's arithmetic unit is taken
char ula_has[NOPCODES + 8];
int has_ula;

// A step that waits for a link's partner has nothing else in it: the state
// stays there for a number of clocks nobody knows, so no value may be
// computed in it and no division may be on its way through it
static int *wait_steps, nwait, cwait;

static int is_wait(int s) {
    int i;
    for (i = 0; i < nwait; i++) {
        if (wait_steps[i] == s) {
            return 1;
        }
    }
    return 0;
}

static void add_wait(int s) {
    if (nwait == cwait) {
        cwait = cwait ? 2 * cwait : 16;
        wait_steps = xgrow(wait_steps, (size_t)cwait * sizeof *wait_steps);
    }
    wait_steps[nwait++] = s;
}

static int ula_free(int s0, int s1) {
    int i;
    for (i = 0; i < nula; i++) {
        if (ula_steps[i] >= s0 && ula_steps[i] <= s1) {
            return 0;
        }
    }
    for (i = s0; i <= s1; i++) {
        if (is_wait(i)) {
            return 0;
        }
    }
    return 1;
}

static int stable(int n) {
    int k = nodes[n].k;
    return k == K_CONST || k == K_VAR || k == K_ACCIN || k == K_STKIN;
}

static void sch_arr(int a) {
    if (sch_stamp[a] != cur_blk) {
        sch_stamp[a] = cur_blk;
        sch_lastw[a] = -1;
        sch_maxr[a] = -1;
    }
}

static int port_free(int a, int step, int idx) {
    int i;
    for (i = 0; i < nrport; i++) {
        if (rports[i].arr == a && rports[i].step == step && rports[i].idx != idx) {
            return 0;
        }
    }
    return 1;
}

static void port_take(int a, int step, int idx) {
    if (nrport == crport) {
        crport = crport ? 2 * crport : 64;
        rports = xgrow(rports, (size_t)crport * sizeof *rports);
    }
    rports[nrport].arr = a;
    rports[nrport].step = step;
    rports[nrport].idx = idx;
    nrport++;
}

// the multiplier is one: MLT is the low word of its product and MLH the high
// one, so the two of the same operands are one product, in one step
static int mul_free(int step, int a, int b) {
    int i;
    for (i = 0; i < nmul; i++) {
        if (mul_steps[i].step == step && (mul_steps[i].a != a || mul_steps[i].b != b)) {
            return 0;
        }
    }
    return 1;
}

// --size: the sums and subtractions of wide words share one adder, one a step,
// as the products share the multiplier. The adder may take the product of its
// step, but nothing may go from the adder to the multiplier, to the unit, to
// an address or to the adder again in one step: the wires would make a loop.
enum { ADDW = 16 }; // the narrowest sum that goes to the shared adder

int has_add;
static int *add_steps, nadd, cadd;

int add_shared(int n) {
    Node *N = &nodes[n];
    return SIZE && N->k == K_OP2 && (N->op == ADD || N->op == O_SUB) &&
           op_width(n, nd_bits[n] > 0 ? nd_bits[n] : NU) >= ADDW;
}

static int add_free(int step) {
    int i;
    for (i = 0; i < nadd; i++) {
        if (add_steps[i] == step) {
            return 0;
        }
    }
    return 1;
}

// whether node n, read in step s, comes from the adder through wires alone
static int from_add(int n, int s) {
    if (n < 0 || nodes[n].step != s || (nodes[n].k != K_OP1 && nodes[n].k != K_OP2)) {
        return 0;
    }
    if (ula_code(nodes[n].op, NULL, NULL)) {
        return 0;
    }
    return add_shared(n) || from_add(nodes[n].a, s) || from_add(nodes[n].b, s);
}

// the step and the delay an operand of a node of step s gives it
static double arg_t(int a, int s) {
    return (a >= 0 && nodes[a].step == s) ? nodes[a].t : 0.0;
}

static void sch_node(int n) {
    Node *N = &nodes[n];
    int s = 0;
    double t, c;
    switch (N->k) {
    case K_CONST:
    case K_VAR:
    case K_ACCIN:
        N->step = 0;
        N->t = 0;
        return;
    case K_STKIN:
        N->step = 0;
        N->t = 0.5;
        return;
    case K_IN:
    case K_CAD:
    case K_BWORD:
        return; // its effect gives the step
    case K_ARD: {
        int a = N->arr, as;
        sch_arr(a);
        as = nodes[N->a].step;
        if (as < sch_lastw[a] + 1) {
            as = sch_lastw[a] + 1; // after the write before it
        }
        if (arg_t(N->a, as) > CHAIN - 1.0 || from_add(N->a, as)) {
            as++;
        }
        while (!port_free(a, as, N->a) || is_wait(arrs[a].async ? as : as + 1)) {
            as++;
        }
        port_take(a, as, N->a);
        N->astep = as;
        if (arrs[a].async) {
            N->step = as;
            N->t = arg_t(N->a, as) + 1.0;
        } else {
            N->step = as + 1;
            N->t = 0.3;
        }
        if (N->step > sch_maxr[a]) {
            sch_maxr[a] = N->step;
        }
        return;
    }
    }
    s = nodes[N->a].step;
    if (N->b >= 0 && nodes[N->b].step > s) {
        s = nodes[N->b].step;
    }
    c = ((N->op == SHL || N->op == SHR || N->op == SRS) && nodes[N->b].k == K_CONST) ? 0
        : (unit_cost > 0 && ula_code(N->op, NULL, NULL)) ? unit_cost
                                                         : op_cost(N->op);
    t = arg_t(N->a, s);
    if (arg_t(N->b, s) > t) {
        t = arg_t(N->b, s);
    }
    if (t > 0 && t + c > CHAIN) {
        s++;
        t = 0;
    }
    if ((from_add(N->a, s) || from_add(N->b, s)) &&
        (N->op == MLT || N->op == MLH || add_shared(n) || ula_code(N->op, NULL, NULL))) {
        s++;
        t = 0;
    }
    if (ula_code(N->op, NULL, NULL)) {
        int lat, k;
        (void)ula_code(N->op, NULL, &lat);
        while (!ula_free(s, s + lat)) {
            s++;
            t = 0;
        }
        for (k = s; k <= s + lat; k++) {
            if (nula == cula) {
                cula = cula ? 2 * cula : 64;
                ula_steps = xgrow(ula_steps, (size_t)cula * sizeof *ula_steps);
            }
            ula_steps[nula++] = k;
        }
        has_ula = 1;
        ula_has[N->op] = 1;
        N->astep = s;
        N->step = s + lat;
        N->t = lat ? c : t + c;
        return;
    }
    while (is_wait(s)) {
        s++;
        t = 0;
    }
    if (N->k == K_OP2 && (N->op == MLT || N->op == MLH)) {
        while (!mul_free(s, N->a, N->b) || is_wait(s)) {
            s++;
            t = 0;
        }
        if (nmul == cmul) {
            cmul = cmul ? 2 * cmul : 64;
            mul_steps = xgrow(mul_steps, (size_t)cmul * sizeof *mul_steps);
        }
        mul_steps[nmul].step = s;
        mul_steps[nmul].a = N->a;
        mul_steps[nmul].b = N->b;
        nmul++;
        has_mul = 1;
        if (N->op == MLH) {
            has_mlh = 1;
        }
    }
    if (add_shared(n)) {
        while (!add_free(s) || is_wait(s)) {
            s++;
            t = 0;
        }
        if (nadd == cadd) {
            cadd = cadd ? 2 * cadd : 64;
            add_steps = xgrow(add_steps, (size_t)cadd * sizeof *add_steps);
        }
        add_steps[nadd++] = s;
        has_add = 1;
    }
    N->step = s;
    N->t = t + c;
}

static int nstep(int n) {
    return n >= 0 ? nodes[n].step : 0;
}

void start_schedule(void) {
    int i;
    sch_lastw = zalloc(((size_t)narr + 1) * sizeof *sch_lastw);
    sch_maxr = zalloc(((size_t)narr + 1) * sizeof *sch_maxr);
    sch_stamp = zalloc(((size_t)narr + 1) * sizeof *sch_stamp);
    for (i = 0; i <= narr; i++) {
        sch_stamp[i] = -1;
    }
}

void schedule(int b) {
    Blk *B = &blks[b];
    int n, e = B->e0, last_io = -1, L = 0, i;
    int top = -1; // the last step with a value or an effect in it so far

    cur_blk = b;
    nrport = 0;
    nmul = 0;
    nadd = 0;
    nula = 0;
    nwait = 0;
    for (n = B->n0; n <= B->n1; n++) {
        // the effects that happened before node n was made
        while (e < B->e1 && effs[e].pos <= n) {
            Eff *E = &effs[e];
            switch (E->k) {
            case E_IN:
                nodes[E->val].step = last_io + 1;
                // with #CKSTEP the word of a port is in a register for the
                // last clock of the step alone: it goes straight into another
                // here, and the operations on it start in the next step
                nodes[E->val].t = (CKSTEP > 1) ? CHAIN : 0;
                while (is_wait(nodes[E->val].step)) {
                    nodes[E->val].step++;
                }
                E->step = last_io = nodes[E->val].step;
                break;
            case E_OUT:
                E->step = nstep(E->val);
                if (E->step <= last_io) {
                    E->step = last_io + 1;
                }
                while (is_wait(E->step)) {
                    E->step++;
                }
                last_io = E->step;
                break;
            case E_TOM:
                // the word is offered in one step, as an output is; the wait
                // is a step of its own after everything placed so far
                E->step = nstep(E->val);
                if (E->step <= last_io) {
                    E->step = last_io + 1;
                }
                while (is_wait(E->step)) {
                    E->step++;
                }
                E->wstep = ((top > E->step) ? top : E->step) + 1;
                add_wait(E->wstep);
                last_io = E->wstep;
                break;
            case E_BOT:
            case E_BIN:
            case E_TMB:
            case E_CDB:
                // the pointer and the count are loaded in one step, and the
                // burst runs in a step of its own, as a wait does
                sch_arr(E->arr);
                E->step = nstep(E->val);
                if (E->step <= last_io) {
                    E->step = last_io + 1;
                }
                while (is_wait(E->step)) {
                    E->step++;
                }
                E->wstep = ((top > E->step) ? top : E->step) + 1;
                add_wait(E->wstep);
                last_io = E->wstep;
                if (E->k == E_BIN || E->k == E_CDB) {
                    sch_lastw[E->arr] = E->wstep;
                    nodes[E->aux].step = E->wstep;
                    nodes[E->aux].t = 0;
                } else if (E->wstep > sch_maxr[E->arr]) {
                    sch_maxr[E->arr] = E->wstep;
                }
                has_burst = 1;
                break;
            case E_CAD:
                E->wstep = ((top > last_io) ? top : last_io) + 1;
                add_wait(E->wstep);
                nodes[E->val].step = E->step = last_io = E->wstep;
                nodes[E->val].t = 0;
                break;
            case E_AWR: {
                int a = E->at;
                sch_arr(a);
                E->step = nstep(E->idx);
                if (nstep(E->val) > E->step) {
                    E->step = nstep(E->val);
                }
                if (sch_maxr[a] > E->step) {
                    E->step = sch_maxr[a]; // not before a read that came first
                }
                if (sch_lastw[a] + 1 > E->step) {
                    E->step = sch_lastw[a] + 1; // one write a step
                }
                while (is_wait(E->step)) {
                    E->step++;
                }
                sch_lastw[a] = E->step;
                break;
            }
            case E_VARW:
                E->step = nstep(E->val);
                break;
            }
            if (E->k != E_VARW || E->live) {
                int es = (E->k == E_TOM || E->k >= E_BOT) ? E->wstep : E->step;
                if (es > L) {
                    L = es;
                }
                if (es > top) {
                    top = es;
                }
            }
            e++;
        }
        if (n < B->n1 && nodes[n].need && nodes[n].k != K_IN && nodes[n].k != K_CAD) {
            sch_node(n);
            if (nodes[n].step > L) {
                L = nodes[n].step;
            }
            if (!stable(n) && nodes[n].step > top) {
                top = nodes[n].step;
            }
        }
    }
    // with #CKSTEP the test of a jump counts as an operation: a word of a port, or
    // a result with no room left in its step, is tested in the next one
    if (CKSTEP > 1 && B->cond >= 0 && nodes[B->cond].step == L && nodes[B->cond].t + 1.0 > CHAIN) {
        L++;
    }
    B->nsteps = L + 1;

    // the step each live variable takes its new value: when the value is
    // there, and not before the last reader of the old one
    {
        int changed = 1;
        for (e = B->e0; e < B->e1; e++) {
            if (effs[e].k == E_VARW && effs[e].live) {
                effs[e].step = stable(effs[e].val) ? 0 : nstep(effs[e].val);
            }
        }
        while (changed) {
            changed = 0;
            for (e = B->e0; e < B->e1; e++) {
                Eff *E = &effs[e];
                int c, f;
                if (E->k != E_VARW || !E->live) {
                    continue;
                }
                c = E->step;
                for (n = B->n0; n < B->n1; n++) {
                    Node *N = &nodes[n];
                    if (!N->need) {
                        continue;
                    }
                    if ((N->a >= 0 && nodes[N->a].k == K_VAR && (int)nodes[N->a].val == E->at) ||
                        (N->b >= 0 && nodes[N->b].k == K_VAR && (int)nodes[N->b].val == E->at)) {
                        if (N->step > c) {
                            c = N->step;
                        }
                    }
                }
                for (f = B->e0; f < B->e1; f++) {
                    Eff *F = &effs[f];
                    if (F == E || (F->k == E_VARW && !F->live)) {
                        continue;
                    }
                    if ((F->val >= 0 && nodes[F->val].k == K_VAR &&
                         (int)nodes[F->val].val == E->at) ||
                        (F->idx >= 0 && nodes[F->idx].k == K_VAR &&
                         (int)nodes[F->idx].val == E->at)) {
                        if (F->step > c) {
                            c = F->step;
                        }
                    }
                }
                // what the block's end reads: the jump's test, the accumulator, the stack
                {
                    int end = 0;
                    if (B->cond >= 0 && nodes[B->cond].k == K_VAR &&
                        (int)nodes[B->cond].val == E->at) {
                        end = 1;
                    }
                    if (B->live_out && B->accout >= 0 && nodes[B->accout].k == K_VAR &&
                        (int)nodes[B->accout].val == E->at) {
                        end = 1;
                    }
                    for (i = 0; i < B->npush; i++) {
                        if (nodes[B->push[i]].k == K_VAR && (int)nodes[B->push[i]].val == E->at) {
                            end = 1;
                        }
                    }
                    if (end && L > c) {
                        c = L;
                    }
                }
                if (c != E->step) {
                    E->step = c;
                    changed = 1;
                }
            }
        }
        // a value a variable holds from some step on needs no register of its own
        for (e = B->e0; e < B->e1; e++) {
            Eff *E = &effs[e];
            if (E->k != E_VARW || !E->live || stable(E->val)) {
                continue;
            }
            if (v_cut[E->at] && nd_bits[E->val] > v_bits[E->at]) {
                continue; // the block itself reads more of it
            }
            if (nodes[E->val].alias < 0) {
                nodes[E->val].alias = e;
            } else if (E->step < effs[nodes[E->val].alias].step) {
                nodes[E->val].alias = e;
            }
        }
    }
}
