// ----------------------------------------------------------------------------
// step 5: the Verilog's words: literals, names, expressions -------------------
// ----------------------------------------------------------------------------

#include "../Headers/verilog.h"

#include "../Headers/graph.h"
#include "../Headers/isa.h"
#include "../Headers/options.h"
#include "../Headers/processor.h"
#include "../Headers/schedule.h"
#include "../Headers/util.h"

#include <stdio.h>
#include <string.h>
#include <stdarg.h>

FILE *fo;
int dry;
int STW;
int n_states;
char *cap;

void P(const char *fmt, ...) {
    if (cap) { // what is written goes to a string
        va_list aq;
        size_t at = strlen(cap);
        va_start(aq, fmt);
        vsnprintf(cap + at, CAP - at, fmt, aq);
        va_end(aq);
        return;
    }
    va_list ap;
    if (dry) {
        return;
    }
    va_start(ap, fmt);
    vfprintf(fo, fmt, ap);
    va_end(ap);
}

int state_of(int b, int step) {
    return blks[b].s0 + step;
}

const char *lit(u64 w) {
    static char buf[8][40];
    static int k;
    k = (k + 1) & 7;
    snprintf(buf[k], sizeof buf[k], "%d'h%llx", NU, (unsigned long long)(w & MASK));
    return buf[k];
}

// --size: the wire of an operation that is written as an earlier one is that
// one: the same words in two states are computed once. (NULL: each has its own)
int *wire_of;

// node n as read in step s of its block
const char *ref(int n, int s) {
    static char buf[16][48];
    static int k;
    Node *N = &nodes[n];
    k = (k + 1) & 15;
    switch (N->k) {
    case K_CONST:
        return lit(N->val);
    case K_VAR:
        snprintf(buf[k], sizeof buf[k], "v%d", (int)N->val);
        return buf[k];
    case K_ACCIN:
        return "acc";
    }
    if (N->k == K_STKIN || N->step == s) {
        snprintf(buf[k], sizeof buf[k], "n%d", wire_of ? wire_of[n] : n);
        return buf[k];
    }
    if (N->alias >= 0 && effs[N->alias].step < s) {
        snprintf(buf[k], sizeof buf[k], "v%d", effs[N->alias].at);
        return buf[k];
    }
    N->temp = 1;
    if (s > N->last) {
        N->last = s;
    }
    snprintf(buf[k], sizeof buf[k], "t%d", N->treg);
    return buf[k];
}

// the sign bit of node n as read in step s (a literal has no bit select)
static const char *sgn(int n, int s) {
    static char buf[8][56];
    static int k;
    k = (k + 1) & 7;
    if (nodes[n].k == K_CONST) {
        return ((nodes[n].val >> (NU - 1)) & 1) ? "1'b1" : "1'b0";
    }
    snprintf(buf[k], sizeof buf[k], "%s[%d]", ref(n, s), NU - 1);
    return buf[k];
}

// the expression of an operation node, its operands read in its own step
void node_expr(int n) {
    Node *N = &nodes[n];
    int s = N->step, h = NU - 1;
    const char *a, *b, *na, *nb;
    if (ula_code(N->op, NULL, NULL)) {
        P("fpu_y");
        return;
    } // its operands go to the unit, in its first step
    a = N->a >= 0 ? ref(N->a, s) : "";
    b = N->b >= 0 ? ref(N->b, s) : "";
    na = N->a >= 0 ? sgn(N->a, s) : "";
    nb = N->b >= 0 ? sgn(N->b, s) : "";
    // x + y and y + x are written the same way, so that two states share them
    if (SIZE && N->k == K_OP2 &&
        (N->op == ADD || N->op == AND || N->op == ORR || N->op == XOR || N->op == EQU) &&
        strcmp(a, b) > 0) {
        const char *t = a;
        a = b;
        b = t;
    }
    if (N->k == K_OP1) {
        switch (N->op) {
        case NEG:
            P("%s - %s", lit(0), a);
            break;
        case ABS:
            P("%s ? (%s - %s) : %s", na, lit(0), a, a);
            break;
        case PST:
            P("%s ? %s : %s", na, lit(0), a);
            break;
        case NRM:
            P("$signed(%s + (%s ? %s : %s)) >>> %d", a, na, lit((u64)(NUGAIN - 1)), lit(0),
              log2i(NUGAIN));
            break;
        case INV:
            P("~%s", a);
            break;
        case LIN:
            P("{%d'd0, %s == %s}", NU - 1, a, lit(0));
            break;
        case O_FFTREV: {
            int i;
            P("{");
            if (FFTSIZ < NU) {
                P("%s[%d:%d], ", a, h, FFTSIZ);
            }
            for (i = 0; i < FFTSIZ && i < NU; i++) {
                P("%s%s[%d]", i ? ", " : "", a, i);
            }
            P("}");
            break;
        }
        }
        return;
    }
    switch (N->op) {
    case ADD:
        if (add_shared(n)) {
            P("add_p");
        } else {
            P("%s + %s", a, b);
        }
        break;
    case O_SUB:
        if (add_shared(n)) {
            P("add_p");
        } else {
            P("%s - %s", a, b);
        }
        break;
    case MLT:
        P("mul_p");
        break;
    case SGN:
        P("%s ? (%s - (%s ? (%s - %s) : %s)) : (%s ? (%s - %s) : %s)", na, lit(0), nb, lit(0), b, b,
          nb, lit(0), b, b);
        break;
    case AND:
        P("%s & %s", a, b);
        break;
    case ORR:
        P("%s | %s", a, b);
        break;
    case XOR:
        P("%s ^ %s", a, b);
        break;
    case LAN:
        P("{%d'd0, (%s != %s) & (%s != %s)}", NU - 1, a, lit(0), b, lit(0));
        break;
    case LOR:
        P("{%d'd0, (%s != %s) | (%s != %s)}", NU - 1, a, lit(0), b, lit(0));
        break;
    case LES:
        P("{%d'd0, $signed(%s) < $signed(%s)}", NU - 1, a, b);
        break;
    case GRE:
        P("{%d'd0, $signed(%s) > $signed(%s)}", NU - 1, a, b);
        break;
    case EQU:
        P("{%d'd0, %s == %s}", NU - 1, a, b);
        break;
    case SHL:
        P("%s << %s", a, b);
        break;
    case SHR:
        P("%s >> %s", a, b);
        break;
    case SRS:
        P("$signed(%s) >>> %s", a, b);
        break;
    case MLH:
        P("mul_w[%d:%d]", 2 * NU - 1, NU);
        break;
    }
}
