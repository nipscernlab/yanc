// ----------------------------------------------------------------------------
// vhdlcomp -- the single file of a SAPHO processor in VHDL (#275) --------------
// ----------------------------------------------------------------------------
// It reads the Verilog leancomp wrote, one file that needs no other
// (<name>_single.sv, the processor, or <name>_lean.sv, the dedicated circuit),
// and writes the same circuit in VHDL, for a project that is VHDL only.
//
// It is not a general converter: it takes the Verilog of SAPHO/ and of
// leancomp, one clock and no latch, and the SystemVerilog they are moving to
// (#290); anything else stops it with the line.
// A converter that guesses gives a circuit that compiles and computes wrong
// (docs/design/vhdl.md: what Icarus Verilog's VHDL target did).
//
// The steps:
//
//   1. read the file into modules (tokens, then a tree a module);
//   2. elaborate from the top: a module with its parameters' values is an
//      entity; the generates, the constant functions and the loops are
//      resolved here, so none of them is in the VHDL;
//   3. write each expression at the width and with the sign Verilog's rules
//      give it (IEEE 1364-2005, 5.4 and 5.5), which VHDL wants spelled out.
//
// In the VHDL a net of one bit is a std_logic and a wider one an unsigned;
// what is signed is said at the operation. The top's vector pins are
// std_logic_vector. It is VHDL-93, so that any tool takes it: a process has
// its sensitivity list and no output is read.
//
// Memory is not freed: the program runs once and ends.
// ----------------------------------------------------------------------------

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>

#include "../Headers/messages.h"
#include "../../yanc_version.h"
#include "../../common/yanc_lang.h"
#include "../../common/console_utf8.h"
#include "../../common/sarif.h"

typedef uint64_t u64;
typedef int64_t i64;

int lang_en = 1;

static const char *src_name = "";   // the file read, for the messages
static const char *src_path = NULL; // and its path, once it is open, for the log of --sarif

static void fatal(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    sarif_sentence("error", strcmp(fmt, MSG_VHDL_ERR_OPEN) ? src_path : NULL, fmt, ap);
    va_end(ap);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    exit(EXIT_FAILURE);
}

static void unsup(int line, const char *what) {
    fatal(MSG_VHDL_ERR_UNSUP, src_name, line, what);
}

static void *zalloc(size_t n) {
    void *p = calloc(1, n ? n : 1);
    if (!p) {
        fprintf(stderr, "vhdlcomp: out of memory\n");
        exit(EXIT_FAILURE);
    }
    return p;
}

// a formatted string of its own
static char *fmt(const char *f, ...) {
    va_list ap;
    int n;
    char *s;
    va_start(ap, f);
    n = vsnprintf(NULL, 0, f, ap);
    va_end(ap);
    s = zalloc((size_t)n + 1);
    va_start(ap, f);
    vsnprintf(s, (size_t)n + 1, f, ap);
    va_end(ap);
    return s;
}

// a text that grows
typedef struct {
    char *s;
    size_t n, cap;
} Buf;

static void add(Buf *b, const char *f, ...) {
    va_list ap;
    int n;
    va_start(ap, f);
    n = vsnprintf(NULL, 0, f, ap);
    va_end(ap);
    if (b->n + (size_t)n + 1 > b->cap) {
        b->cap = 2 * (b->n + (size_t)n + 1) + 256;
        b->s = realloc(b->s, b->cap);
        if (!b->s) {
            fprintf(stderr, "vhdlcomp: out of memory\n");
            exit(EXIT_FAILURE);
        }
    }
    va_start(ap, f);
    vsnprintf(b->s + b->n, (size_t)n + 1, f, ap);
    va_end(ap);
    b->n += (size_t)n;
}

static const char *text_of(const Buf *b) {
    return b->s ? b->s : "";
}

// ----------------------------------------------------------------------------
// the tokens -------------------------------------------------------------------
// ----------------------------------------------------------------------------

enum { T_END, T_ID, T_NUM, T_FILL, T_STR, T_ATTR, T_OP };

typedef struct {
    int k, line, w, s;
    u64 v;
    char *t;
} Tok; // T_NUM: value, width, signed; T_FILL: '0 or '1, its value

static Tok *tok;
static int ntok, tp; // tp: the token being read

static int id_char(int c) {
    return isalnum(c) || c == '_' || c == '$';
}

static Tok *new_tok(int k, int line, const char *a, size_t n) {
    static int cap;
    Tok *t;
    if (ntok == cap) {
        cap = cap ? 2 * cap : 4096;
        tok = realloc(tok, (size_t)cap * sizeof *tok);
        if (!tok) {
            fprintf(stderr, "vhdlcomp: out of memory\n");
            exit(EXIT_FAILURE);
        }
    }
    t = &tok[ntok++];
    memset(t, 0, sizeof *t);
    t->k = k;
    t->line = line;
    t->t = zalloc(n + 1);
    memcpy(t->t, a, n);
    return t;
}

static int clog2(u64 n) {
    int b = 0;
    while (b < 63 && ((u64)1 << b) < n) {
        b++;
    }
    return b;
}

static void lex(const char *p) {
    static const char *const ops[] = {">>>", "<<<", "===", "!==", "<=", ">=", "==", "!=", "&&",
                                      "||",  "<<",  ">>",  "+:",  "-:", "~&", "~|", "~^", "^~",
                                      "**",  "::",  "++",  "--",  "+=", "-=", NULL};
    int line = 1, i;
    while (*p) {
        const char *a = p;
        if (*p == '\n') {
            line++;
            p++;
            continue;
        }
        if (isspace((unsigned char)*p)) {
            p++;
            continue;
        }
        if (p[0] == '/' && p[1] == '/') {
            while (*p && *p != '\n') {
                p++;
            }
            continue;
        }
        if (p[0] == '/' && p[1] == '*') {
            for (p += 2; *p && !(p[0] == '*' && p[1] == '/'); p++) {
                if (*p == '\n') {
                    line++;
                }
            }
            if (*p) {
                p += 2;
            }
            continue;
        }
        if (*p == '`') {
            unsup(line, "`");
        }
        // (* an attribute *), and not the (*) of an always
        if (p[0] == '(' && p[1] == '*') {
            const char *q = p + 2;
            while (*q == ' ' || *q == '\t') {
                q++;
            }
            if (*q != ')') {
                int in = 0;
                for (q = p + 2; *q && (in || !(q[0] == '*' && q[1] == ')')); q++) {
                    if (*q == '\\' && in) {
                        q++;
                    } else if (*q == '"') {
                        in = !in;
                    }
                    if (*q == '\n') {
                        line++;
                    }
                }
                new_tok(T_ATTR, line, p + 2, (size_t)(q - p - 2));
                p = *q ? q + 2 : q;
                continue;
            }
        }
        if (*p == '"') {
            for (p++; *p && *p != '"'; p++) {
                if (*p == '\\' && p[1]) {
                    p++;
                }
            }
            new_tok(T_STR, line, a + 1, (size_t)(p - a - 1));
            if (*p) {
                p++;
            }
            continue;
        }
        if (p[0] == '\'' && p[1] == '(') { // a cast
            p += 2;
            new_tok(T_OP, line, a, 2);
            continue;
        }
        if (p[0] == '\'' && (p[1] == '0' || p[1] == '1') && !id_char((unsigned char)p[2])) {
            p += 2;
            new_tok(T_FILL, line, a, 2)->v = (u64)(a[1] - '0');
            continue;
        }
        if (isdigit((unsigned char)*p) || *p == '\'') {
            u64 v = 0;
            int w = 32, s = 1, sized = 0;
            Tok *t;
            while (isdigit((unsigned char)*p) || *p == '_') {
                if (*p != '_') {
                    v = v * 10 + (u64)(*p - '0');
                }
                p++;
            }
            if (*p == '\'' && p[1] != '(') {
                int base = 0, d;
                sized = p != a;
                if (sized) {
                    w = (int)v;
                }
                v = 0;
                s = 0;
                p++;
                if (*p == 's' || *p == 'S') {
                    s = 1;
                    p++;
                }
                switch (tolower((unsigned char)*p)) {
                case 'b':
                    base = 2;
                    break;
                case 'h':
                    base = 16;
                    break;
                case 'd':
                    base = 10;
                    break;
                case 'o':
                    base = 8;
                    break;
                }
                if (!base) {
                    unsup(line, "a literal's base");
                }
                for (p++; isalnum((unsigned char)*p) || *p == '_' || *p == '?'; p++) {
                    if (*p == '_') {
                        continue;
                    }
                    d = isdigit((unsigned char)*p) ? *p - '0'
                                                   : tolower((unsigned char)*p) - 'a' + 10;
                    if (d < 0 || d >= base) {
                        unsup(line, "x, z or ? in a literal");
                    }
                    if (v > (~(u64)0 - (u64)d) / (u64)base) {
                        unsup(line, "a literal over 64 bits");
                    }
                    v = v * (u64)base + (u64)d;
                }
                if (w < 64) {
                    v &= ((u64)1 << w) - 1;
                }
            }
            t = new_tok(T_NUM, line, a, (size_t)(p - a));
            t->v = v;
            t->w = w;
            t->s = s;
            if (w < 1) {
                unsup(line, "a literal of no bits");
            }
            continue;
        }
        if (isalpha((unsigned char)*p) || *p == '_' || *p == '$') {
            while (id_char((unsigned char)*p)) {
                p++;
            }
            new_tok(T_ID, line, a, (size_t)(p - a));
            continue;
        }
        for (i = 0; ops[i]; i++) {
            if (!strncmp(p, ops[i], strlen(ops[i]))) {
                break;
            }
        }
        p += ops[i] ? strlen(ops[i]) : 1;
        new_tok(T_OP, line, a, (size_t)(p - a));
    }
    new_tok(T_END, line, "end of file", 11);
}

static int is(const char *t) {
    return (tok[tp].k == T_ID || tok[tp].k == T_OP) && !strcmp(tok[tp].t, t);
}
static int got(const char *t) {
    if (!is(t)) {
        return 0;
    }
    tp++;
    return 1;
}
static void need(const char *t) {
    if (!got(t)) {
        fatal(MSG_VHDL_ERR_SYNTAX, src_name, tok[tp].line, t, tok[tp].t);
    }
}
static char *need_id(void) {
    if (tok[tp].k != T_ID) {
        fatal(MSG_VHDL_ERR_SYNTAX, src_name, tok[tp].line, M("um nome", "a name"), tok[tp].t);
    }
    return tok[tp++].t;
}

// ----------------------------------------------------------------------------
// the tree of a module ----------------------------------------------------------
// ----------------------------------------------------------------------------

typedef struct Expr Expr;
enum {
    E_NUM,
    E_STR,
    E_ID,
    E_DOT,
    E_IDX,
    E_RANGE,
    E_PLUS,
    E_MINUS,
    E_UN,
    E_BIN,
    E_TER,
    E_CAT,
    E_REP,
    E_CALL,
    E_FILL, // '0 or '1, as wide as its context
    E_CAST, // a'(b), b in a bits
    E_PKG   // a, in the package t
};
struct Expr {
    int k, line, w, s;
    u64 v;
    const char *t;          // the name, or the operator
    const char *pkg;        // E_CALL: the package of the function, NULL if none is named
    Expr *a, *b, *c, *next; // next: the list of a concatenation or of the arguments (first in a)
};

typedef struct Stmt Stmt;
enum { S_BLOCK, S_IF, S_CASE, S_FOR, S_ASSIGN, S_RETURN, S_NULL };
struct Stmt {
    int k, line, nb;    // nb: a nonblocking assignment
    int own;            // S_FOR: it declares its variable, for (int i = 0; ...)
    Expr *lhs, *rhs;    // S_IF, S_CASE and S_FOR: the condition in rhs; S_RETURN: the function
                        // and its value
    Stmt *a, *b, *next; // S_IF: then, else; S_BLOCK: the first; S_FOR: init, step
    Stmt *body;         // S_FOR
    struct Arm {
        Expr *labels;
        Stmt *s;
        struct Arm *next;
    } *arms; // S_CASE: labels NULL is the default
};

typedef struct Item Item;
enum {
    I_PARAM,
    I_LOCAL,
    I_NET,
    I_INTEGER,
    I_GENVAR,
    I_ASSIGN,
    I_ALWAYS,
    I_INITIAL,
    I_INST,
    I_IF,
    I_FOR,
    I_BLOCK,
    I_FUNC
};
typedef struct Conn {
    const char *name;
    Expr *e;
    int line;
    struct Conn *next;
} Conn;
struct Item {
    int k, line, dir, reg, s, integer; // dir: 1 input, 2 output
    const char *name, *mod, *attr;
    Expr *m, *l;   // the range [m:l]
    Expr *dm, *dl; // the memory's [dm:dl]
    Expr *init;    // a value, a parameter's or a net's; I_ASSIGN: the right side; I_IF, I_FOR: the
                   // condition
    Expr *lhs;     // I_ASSIGN
    Stmt *st;      // I_ALWAYS, I_INITIAL, I_FUNC
    const char *clk;   // I_ALWAYS: the clock (NULL: combinational)
    int comb;          // I_ALWAYS: an always_comb, which must not hold a value
    Expr *from, *step; // I_FOR
    int own;           // I_FOR: it declares its variable, for (genvar i = 0; ...)
    Item *a, *b,
        *next;        // I_IF: the two branches; I_FOR, I_BLOCK: the body; I_FUNC: its declarations
    Conn *par, *port; // I_INST
};

typedef struct Module {
    const char *name, *attr;
    Item *params, *ports, *items;
    int line, nent;
    struct Module *next;
} Module;
static Module *mods;

// a type a typedef names
typedef struct Type {
    const char *pkg, *name; // pkg: NULL for one of the module being read
    Item d;                 // its range and sign, as a declaration has them
    struct Type *next;
} Type;
static Type *types;
static const char *cur_pkg; // the package being read, NULL in a module
static const char *cur_fn;  // the function being read

static Expr *new_e(int k, int line) {
    Expr *e = zalloc(sizeof *e);
    e->k = k;
    e->line = line;
    return e;
}

static Expr *p_expr(void);

static Expr *p_concat(void) // after the {
{
    Expr *e = new_e(E_CAT, tok[tp].line), **q = &e->a;
    for (;;) {
        Expr *x = p_expr();
        if (is("{")) { // {n{...}}
            Expr *r = new_e(E_REP, x->line);
            tp++;
            r->a = x;
            r->b = p_concat();
            x = r;
        }
        // an expression used twice in one list never happens: each parse makes a new one
        *q = x;
        q = &x->next;
        if (got("}")) {
            return e;
        }
        need(",");
    }
}

static Expr *p_name(void);

// e, or the cast it is the size of: e'(...)
static Expr *p_cast(Expr *e) {
    while (got("'(")) {
        Expr *n = new_e(E_CAST, e->line);
        n->a = e;
        n->b = p_expr();
        need(")");
        e = n;
    }
    return e;
}

static Expr *num(u64 v, int line) {
    Expr *e = new_e(E_NUM, line);
    e->v = v;
    e->w = 32;
    e->s = 1;
    return e;
}

static Expr *binary(const char *t, Expr *a, Expr *b) {
    Expr *e = new_e(E_BIN, a->line);
    e->t = t;
    e->a = a;
    e->b = b;
    return e;
}

static Expr *p_primary(void) {
    Tok *t = &tok[tp];
    Expr *e;
    if (t->k == T_NUM) {
        tp++;
        e = new_e(E_NUM, t->line);
        e->v = t->v;
        e->w = t->w;
        e->s = t->s;
        return p_cast(e);
    }
    if (t->k == T_FILL) {
        tp++;
        e = new_e(E_FILL, t->line);
        e->v = t->v;
        return e;
    }
    if (t->k == T_STR) {
        tp++;
        e = new_e(E_STR, t->line);
        e->t = t->t;
        return e;
    }
    if (got("(")) {
        e = p_expr();
        need(")");
        return p_cast(e);
    }
    if (got("{")) {
        return p_concat();
    }
    return p_cast(p_name());
}

static Type *p_type_name(void);

// a name with what follows it: a call's arguments, indices, a scope's names;
// or a type, which only a cast can follow
static Expr *p_name(void) {
    Tok *t = &tok[tp];
    Expr *e;
    const char *pkg = NULL;
    Type *ty = p_type_name();
    if (ty) { // type'(...): the width of the type is the size of the cast
        if (!is("'(")) {
            need("'(");
        }
        if (ty->d.s) {
            unsup(t->line, "a cast to a signed type");
        }
        return ty->d.m ? binary("+", binary("-", ty->d.m, ty->d.l), num(1, t->line))
                       : num(1, t->line);
    }
    if (t->k == T_ID && tok[tp + 1].k == T_OP && !strcmp(tok[tp + 1].t, "::")) {
        pkg = need_id();
        need("::");
    }
    e = new_e(E_ID, t->line);
    e->t = need_id();
    e->pkg = pkg;
    if (is("(")) {
        Expr **q = &e->a;
        e->k = E_CALL;
        tp++;
        for (;;) {
            *q = p_expr();
            q = &(*q)->next;
            if (got(")")) {
                break;
            }
            need(",");
        }
        return e;
    }
    if (pkg) {
        Expr *n = new_e(E_PKG, t->line);
        n->t = pkg;
        n->a = e;
        e = n;
    }
    for (;;) {
        Expr *n;
        if (got("[")) {
            n = new_e(E_IDX, t->line);
            n->a = e;
            n->b = p_expr();
            if (got(":")) {
                n->k = E_RANGE;
                n->c = p_expr();
            } else if (got("+:")) {
                n->k = E_PLUS;
                n->c = p_expr();
            } else if (got("-:")) {
                n->k = E_MINUS;
                n->c = p_expr();
            }
            need("]");
            e = n;
        } else if (got(".")) {
            n = new_e(E_DOT, t->line);
            n->a = e;
            n->t = need_id();
            e = n;
        } else {
            return e;
        }
    }
}

static Expr *p_unary(void) {
    static const char *const un[] = {"-", "+",  "!",  "~",  "&",  "|",
                                     "^", "~&", "~|", "~^", "^~", NULL};
    int i, line = tok[tp].line;
    for (i = 0; un[i]; i++) {
        if (is(un[i])) {
            Expr *e = new_e(E_UN, line);
            tp++;
            e->t = un[i];
            e->a = p_unary();
            return e;
        }
    }
    return p_primary();
}

static int prec(const char *t) {
    static const struct {
        const char *t;
        int p;
    } tab[] = {{"**", 12}, {"*", 11},  {"/", 11},  {"%", 11},  {"+", 10}, {"-", 10}, {"<<", 9},
               {">>", 9},  {"<<<", 9}, {">>>", 9}, {"<", 8},   {"<=", 8}, {">", 8},  {">=", 8},
               {"==", 7},  {"!=", 7},  {"===", 7}, {"!==", 7}, {"&", 6},  {"^", 5},  {"~^", 5},
               {"^~", 5},  {"|", 4},   {"&&", 3},  {"||", 2},  {NULL, 0}};
    int i;
    if (tok[tp].k != T_OP) {
        return 0;
    }
    for (i = 0; tab[i].t; i++) {
        if (!strcmp(t, tab[i].t)) {
            return tab[i].p;
        }
    }
    return 0;
}

static Expr *p_binary(int min) {
    Expr *e = p_unary();
    int p;
    while ((p = prec(tok[tp].t)) >= min && p > 0) {
        Expr *n = new_e(E_BIN, tok[tp].line);
        n->t = tok[tp++].t;
        n->a = e;
        n->b = p_binary(p + 1);
        e = n;
    }
    return e;
}

static Expr *p_expr(void) {
    Expr *e = p_binary(1);
    if (got("?")) {
        Expr *n = new_e(E_TER, e->line);
        n->c = e;
        n->a = p_expr();
        need(":");
        n->b = p_expr();
        return n;
    }
    return e;
}

static Expr *p_lvalue(void) {
    if (got("{")) {
        return p_concat();
    }
    return p_primary();
}

static Stmt *new_s(int k) {
    Stmt *s = zalloc(sizeof *s);
    s->k = k;
    s->line = tok[tp].line;
    return s;
}

static Stmt *p_assign(void) // without the ;
{
    Stmt *s = new_s(S_ASSIGN);
    s->lhs = p_lvalue();
    if (got("++")) {
        s->rhs = binary("+", s->lhs, num(1, s->line));
        return s;
    }
    if (got("--")) {
        s->rhs = binary("-", s->lhs, num(1, s->line));
        return s;
    }
    if (got("+=")) {
        s->rhs = binary("+", s->lhs, p_expr());
        return s;
    }
    if (got("-=")) {
        s->rhs = binary("-", s->lhs, p_expr());
        return s;
    }
    if (got("<=")) {
        s->nb = 1;
    } else {
        need("=");
    }
    s->rhs = p_expr();
    return s;
}

// the name an end, an endmodule or an endfunction may repeat
static void end_name(void) {
    if (got(":")) {
        need_id();
    }
}

static Stmt *p_stmt(void) {
    Stmt *s;
    if (got(";")) {
        return new_s(S_NULL);
    }
    if (is("begin")) {
        Stmt **q;
        s = new_s(S_BLOCK);
        tp++;
        if (got(":")) {
            need_id();
        }
        for (q = &s->a; !got("end"); q = &(*q)->next) {
            *q = p_stmt();
        }
        end_name();
        return s;
    }
    // what they promise a simulator does not change the circuit
    if (is("unique") || is("unique0") || is("priority")) {
        tp++;
    }
    if (is("if")) {
        s = new_s(S_IF);
        tp++;
        need("(");
        s->rhs = p_expr();
        need(")");
        s->a = p_stmt();
        if (got("else")) {
            s->b = p_stmt();
        }
        return s;
    }
    if (is("case")) {
        struct Arm **q;
        s = new_s(S_CASE);
        tp++;
        need("(");
        s->rhs = p_expr();
        need(")");
        for (q = &s->arms; !got("endcase"); q = &(*q)->next) {
            *q = zalloc(sizeof **q);
            if (got("default")) {
                got(":");
            } else {
                Expr **l = &(*q)->labels;
                for (;;) {
                    *l = p_expr();
                    l = &(*l)->next;
                    if (got(":")) {
                        break;
                    }
                    need(",");
                }
            }
            (*q)->s = p_stmt();
        }
        return s;
    }
    if (is("for")) {
        s = new_s(S_FOR);
        tp++;
        need("(");
        s->own = got("int") || got("integer");
        s->a = p_assign();
        need(";");
        s->rhs = p_expr();
        need(";");
        s->b = p_assign();
        need(")");
        s->body = p_stmt();
        return s;
    }
    if (tok[tp].k == T_ID && tok[tp].t[0] == '$') {
        unsup(tok[tp].line, tok[tp].t);
    }
    if (is("return")) {
        if (!cur_fn) {
            unsup(tok[tp].line, "return");
        }
        s = new_s(S_RETURN);
        tp++;
        s->lhs = new_e(E_ID, s->line);
        s->lhs->t = cur_fn;
        s->rhs = p_expr();
        need(";");
        return s;
    }
    s = p_assign();
    need(";");
    return s;
}

static Item *new_i(int k) {
    Item *i = zalloc(sizeof *i);
    i->k = k;
    i->line = tok[tp].line;
    return i;
}

static void p_range(Item *d) {
    if (got("signed")) {
        d->s = 1;
    } else {
        got("unsigned");
    }
    if (got("[")) {
        d->m = p_expr();
        need(":");
        d->l = p_expr();
        need("]");
        if (is("[")) {
            unsup(tok[tp].line, "a packed array of more than one dimension");
        }
    }
}

// an expression of the package pkg, read where its names are not known
static Expr *in_pkg(const char *pkg, Expr *e) {
    Expr *n;
    if (!e || !pkg || (cur_pkg && !strcmp(pkg, cur_pkg))) {
        return e;
    }
    n = new_e(E_PKG, e->line);
    n->t = pkg;
    n->a = e;
    return n;
}

// the type named here, NULL (and nothing read) when there is none
static Type *p_type_name(void) {
    const char *pkg = cur_pkg, *name = tok[tp].t;
    int n = 1;
    Type *t, *r;
    if (tok[tp].k != T_ID) {
        return NULL;
    }
    if (tok[tp + 1].k == T_OP && !strcmp(tok[tp + 1].t, "::") && tok[tp + 2].k == T_ID) {
        pkg = name;
        name = tok[tp + 2].t;
        n = 3;
    }
    for (t = types; t; t = t->next) {
        if (!strcmp(t->name, name) && (pkg ? t->pkg && !strcmp(t->pkg, pkg) : !t->pkg)) {
            break;
        }
    }
    if (!t) {
        return NULL;
    }
    tp += n;
    r = zalloc(sizeof *r);
    *r = *t;
    r->d.m = in_pkg(t->pkg, t->d.m);
    r->d.l = in_pkg(t->pkg, t->d.l);
    return r;
}

// The type of a declaration, left in d: 1 when one is written, 0 when there is
// at most a range. An int is integer, as Verilog's.
static int p_type(Item *d) {
    Type *t;
    if (is("logic") || is("bit") || is("reg") || is("wire")) {
        d->reg = !is("wire");
        tp++;
        p_range(d);
        return 1;
    }
    if (got("int") || got("integer")) {
        if (got("unsigned")) {
            d->reg = 1;
            d->m = num(31, tok[tp].line);
            d->l = num(0, tok[tp].line);
        } else {
            got("signed");
            d->integer = d->s = 1;
        }
        return 1;
    }
    t = p_type_name();
    if (t) {
        d->reg = 1;
        d->m = t->d.m;
        d->l = t->d.l;
        d->s = t->d.s;
        d->integer = t->d.integer;
        return 1;
    }
    p_range(d);
    return 0;
}

// an enum, its type left in d: each name is a localparam, added at q
static Item **p_enum(Item *d, Item **q) {
    Expr *prev = NULL;
    need("enum");
    if (is("{")) {
        d->integer = d->s = 1;
    } else {
        p_type(d);
    }
    need("{");
    do {
        Item *i = zalloc(sizeof *i);
        *i = *d;
        i->k = I_LOCAL;
        i->line = tok[tp].line;
        i->name = need_id();
        i->init = got("=") ? p_expr() : prev ? binary("+", prev, num(1, i->line)) : num(0, i->line);
        prev = new_e(E_ID, i->line);
        prev->t = i->name;
        *q = i;
        q = &i->next;
    } while (got(","));
    need("}");
    d->reg = 1;
    return q;
}

static Item **p_typedef(Item **q) {
    Type *t = zalloc(sizeof *t);
    need("typedef");
    if (is("enum")) {
        q = p_enum(&t->d, q);
    } else if (!p_type(&t->d)) {
        unsup(tok[tp].line, fmt("typedef %s", tok[tp].t));
    }
    t->pkg = cur_pkg;
    t->name = need_id();
    need(";");
    t->next = types;
    types = t;
    return q;
}

// the names of a declaration, after its type (d has the type)
static Item **p_names(Item *d, Item **q) {
    do {
        Item *i = zalloc(sizeof *i);
        *i = *d;
        i->line = tok[tp].line;
        i->name = need_id();
        if (got("[")) {
            i->dm = p_expr();
            if (got(":")) {
                i->dl = p_expr();
            } else { // [n] is [0:n-1]
                i->dl = binary("-", i->dm, num(1, i->line));
                i->dm = num(0, i->line);
            }
            need("]");
        }
        if (got("=")) {
            i->init = p_expr();
        }
        *q = i;
        q = &i->next;
    } while (got(","));
    return q;
}

static Conn *p_conns(void) // after the (
{
    Conn *first = NULL, **q = &first;
    if (got(")")) {
        return NULL;
    }
    do {
        Conn *c = zalloc(sizeof *c);
        c->line = tok[tp].line;
        if (got(".")) {
            c->name = need_id();
            if (got("(")) {
                if (!is(")")) {
                    c->e = p_expr();
                }
                need(")");
            } else { // .name is .name(name)
                c->e = new_e(E_ID, c->line);
                c->e->t = c->name;
            }
        } else {
            c->e = p_expr();
        }
        *q = c;
        q = &c->next;
    } while (got(","));
    need(")");
    return first;
}

static Item **p_item(Item **q);

static Item *p_gen_block(void) // the body of a generate if or for: an I_BLOCK
{
    Item *b = new_i(I_BLOCK), **q = &b->a;
    if (got("begin")) {
        if (got(":")) {
            b->name = need_id();
        }
        while (!got("end")) {
            q = p_item(q);
        }
        end_name();
    } else {
        p_item(q);
    }
    return b;
}

static Item **p_item(Item **q) {
    Item *i;
    const char *attr = NULL;
    if (tok[tp].k == T_ATTR) {
        attr = tok[tp++].t;
    }
    if (got(";")) {
        return q;
    }
    if (got("generate")) {
        while (!got("endgenerate")) {
            q = p_item(q);
        }
        return q;
    }
    if (is("parameter") || is("localparam")) {
        i = new_i(is("parameter") ? I_PARAM : I_LOCAL);
        tp++;
        if (!got("string")) {
            p_type(i);
        }
        q = p_names(i, q);
        need(";");
        return q;
    }
    if (is("typedef")) {
        return p_typedef(q);
    }
    if (got("genvar")) {
        i = new_i(I_GENVAR);
        i->integer = i->s = 1;
        q = p_names(i, q);
        need(";");
        return q;
    }
    if (is("always_latch") || is("import") || is("struct") || is("union") || is("interface")) {
        unsup(tok[tp].line, tok[tp].t);
    }
    i = new_i(I_NET);
    if (is("enum")) {
        q = p_enum(i, q);
        i->k = I_NET;
    } else if (!p_type(i)) {
        i = NULL;
    }
    if (i) { // a declaration
        i->attr = attr;
        if (i->integer) {
            i->k = I_INTEGER;
        }
        q = p_names(i, q);
        need(";");
        return q;
    }
    if (got("assign")) {
        do {
            i = new_i(I_ASSIGN);
            i->lhs = p_lvalue();
            need("=");
            i->init = p_expr();
            *q = i;
            q = &i->next;
        } while (got(","));
        need(";");
        return q;
    }
    if (is("always_comb")) {
        i = new_i(I_ALWAYS);
        i->comb = 1;
        tp++;
        i->st = p_stmt();
        *q = i;
        return &i->next;
    }
    if (is("always") || is("always_ff")) {
        int ff = is("always_ff");
        i = new_i(I_ALWAYS);
        tp++;
        need("@");
        if (ff && !(is("(") && !strcmp(tok[tp + 1].t, "posedge"))) {
            unsup(i->line, "always_ff");
        }
        if (!got("*")) {
            need("(");
            if (got("posedge")) {
                i->clk = need_id();
            } else if (!got("*")) {
                unsup(i->line, "always");
            }
            need(")");
        }
        i->st = p_stmt();
        *q = i;
        return &i->next;
    }
    if (is("initial")) {
        i = new_i(I_INITIAL);
        tp++;
        i->st = p_stmt();
        *q = i;
        return &i->next;
    }
    if (is("if")) {
        i = new_i(I_IF);
        tp++;
        need("(");
        i->init = p_expr();
        need(")");
        i->a = p_gen_block();
        if (got("else")) {
            i->b = p_gen_block();
        }
        *q = i;
        return &i->next;
    }
    if (is("for")) {
        i = new_i(I_FOR);
        tp++;
        need("(");
        i->own = got("genvar");
        i->name = need_id();
        need("=");
        i->from = p_expr();
        need(";");
        i->init = p_expr();
        need(";");
        {
            Stmt *st = p_assign();
            if (st->nb || st->lhs->k != E_ID || strcmp(st->lhs->t, i->name)) {
                unsup(i->line, "for");
            }
            i->step = st->rhs;
        }
        need(")");
        i->a = p_gen_block();
        *q = i;
        return &i->next;
    }
    if (is("begin")) {
        i = p_gen_block();
        *q = i;
        return &i->next;
    }
    if (is("function")) {
        Item **d;
        i = new_i(I_FUNC);
        tp++;
        got("automatic");
        p_type(i);
        i->name = need_id();
        cur_fn = i->name;
        d = &i->a;
        need("(");
        do {
            Item *a = new_i(I_NET);
            need("input");
            p_type(a);
            a->dir = 1;
            a->k = a->integer ? I_INTEGER : I_NET;
            a->name = need_id();
            *d = a;
            d = &a->next;
        } while (got(","));
        need(")");
        need(";");
        while (is("integer") || is("int") || is("reg") || is("logic") || is("bit")) {
            d = p_item(d);
        }
        i->st = new_s(S_BLOCK);
        for (Stmt **st = &i->st->a; !got("endfunction"); st = &(*st)->next) {
            *st = p_stmt();
        }
        end_name();
        cur_fn = NULL;
        *q = i;
        return &i->next;
    }
    // an instance: <module> [#(...)] <name> (...);
    i = new_i(I_INST);
    i->mod = need_id();
    if (got("#")) {
        need("(");
        i->par = p_conns();
    }
    i->name = need_id();
    need("(");
    i->port = p_conns();
    need(";");
    *q = i;
    return &i->next;
}

static void p_module(const char *attr) {
    Module *m = zalloc(sizeof *m), **mq;
    Type *known = types; // the types of the module end with it
    Item **q;
    m->line = tok[tp].line;
    m->attr = attr;
    need("module");
    m->name = need_id();
    if (got("#")) {
        Item *d = NULL;
        need("(");
        q = &m->params;
        do {
            if (got("parameter") || !d) {
                d = new_i(I_PARAM);
                if (!got("string")) {
                    p_type(d);
                }
            }
            Item *i = zalloc(sizeof *i);
            *i = *d;
            i->line = tok[tp].line;
            i->name = need_id();
            need("=");
            i->init = p_expr();
            *q = i;
            q = &i->next;
        } while (got(","));
        need(")");
    }
    if (got("(") && !got(")")) {
        Item *d = NULL;
        q = &m->ports;
        do {
            if (is("input") || is("output")) {
                d = new_i(I_NET);
                d->dir = is("input") ? 1 : 2;
                tp++;
                p_type(d);
            } else if (d) { // a type of its own, and the direction of the port before
                Item *t = new_i(I_NET);
                t->dir = d->dir;
                if (p_type(t)) {
                    d = t;
                }
            }
            if (d && d->integer) {
                unsup(tok[tp].line, "an int at a port");
            }
            if (!d) {
                unsup(tok[tp].line, "a port with no direction");
            }
            Item *i = zalloc(sizeof *i);
            *i = *d;
            i->line = tok[tp].line;
            i->name = need_id();
            if (got("=")) {
                i->init = p_expr();
            }
            *q = i;
            q = &i->next;
        } while (got(","));
        need(")");
    }
    need(";");
    for (q = &m->items; !got("endmodule");) {
        q = p_item(q);
    }
    end_name();
    types = known;
    for (mq = &mods; *mq; mq = &(*mq)->next)
        ;
    *mq = m;
}

// ----------------------------------------------------------------------------
// the names of an entity ---------------------------------------------------------
// ----------------------------------------------------------------------------

typedef struct {
    u64 v;
    int w, s;
} Val; // over 64 bits: v, extended by its sign

enum { Y_CONST, Y_NET, Y_FUNC, Y_SCOPE, Y_VAR };
typedef struct Sym Sym;
typedef struct Scope Scope;
struct Sym {
    int k;
    const char *name; // in the Verilog, "name[3]" for a generate loop's scope
    Val val;          // Y_CONST, Y_VAR (an integer: a value while its loop or function runs)
    int bound;        // Y_VAR: it has a value now
    Item *fn;
    Scope *sc; // Y_FUNC, Y_SCOPE
    // Y_NET
    const char *vn;          // the name in the VHDL
    int w, s, base, up, dir; // up: the left index is the smaller one
    int depth, dbase;        // a memory: words (0: not one), its first index
    int read, written, has_init;
    Val init;
    Val *minit;
    char *mset; // a memory's contents
    const char *attr;
    int as_var; // inside a combinational process that writes it: its variable
    int outer;  // an output with a signal of its own behind it
    Sym *next;
};
struct Scope {
    Scope *up;
    Sym *syms, *last;
    const char *prefix;
};

// the packages, each with its constants and functions
typedef struct Package {
    const char *name;
    Scope *sc;
    struct Package *next;
} Package;
static Package *packages;

static Scope *pkg_scope(const char *name, int line) {
    Package *p;
    for (p = packages; p; p = p->next) {
        if (!strcmp(p->name, name)) {
            return p->sc;
        }
    }
    fatal(MSG_VHDL_ERR_NAME, src_name, line, name);
    return NULL;
}

static char **used;
static int nused; // the VHDL names taken in this entity, in lower case

static int is_used(const char *l) {
    int i;
    for (i = 0; i < nused; i++) {
        if (!strcmp(used[i], l)) {
            return 1;
        }
    }
    return 0;
}

static const char *const reserved[] = {
    // VHDL-93, -2002 and -2008
    "abs", "access", "after", "alias", "all", "and", "architecture", "array", "assert", "assume",
    "attribute", "begin", "block", "body", "buffer", "bus", "case", "component", "configuration",
    "constant", "context", "cover", "default", "disconnect", "downto", "else", "elsif", "end",
    "entity", "exit", "fairness", "file", "for", "force", "function", "generate", "generic",
    "group", "guarded", "if", "impure", "in", "inertial", "inout", "is", "label", "library",
    "linkage", "literal", "loop", "map", "mod", "nand", "new", "next", "nor", "not", "null", "of",
    "on", "open", "or", "others", "out", "package", "parameter", "port", "postponed", "procedure",
    "process", "property", "protected", "pure", "range", "record", "register", "reject", "release",
    "rem", "report", "restrict", "return", "rol", "ror", "select", "sequence", "severity", "shared",
    "signal", "sla", "sll", "sra", "srl", "strong", "subtype", "then", "to", "transport", "type",
    "unaffected", "units", "until", "use", "variable", "vmode", "vprop", "vunit", "wait", "when",
    "while", "with", "xnor", "xor",
    // what the file uses of the packages, and its own functions
    "ieee", "work", "std", "std_logic", "std_logic_vector", "unsigned", "signed", "natural",
    "integer", "boolean", "string", "true", "false", "resize", "to_integer", "to_unsigned",
    "shift_left", "shift_right", "rising_edge", "rtl", "b2s", "b2i", "any", "every", "parity", "zx",
    "sx", "lsb", "sel", "shl", "shr", "sar", "rep", "bit_at", "word", "inside", NULL};

// a VHDL name for a Verilog one, not taken yet in the entity
static const char *vhdl_name(const char *want) {
    char *n = zalloc(strlen(want) + 8), *l, *base;
    size_t j = 0;
    int i, res = 0;
    for (i = 0; want[i]; i++) {
        char c = isalnum((unsigned char)want[i]) ? want[i] : '_';
        if (c == '_' && (j == 0 || n[j - 1] == '_')) {
            continue; // none at the start, none twice
        }
        n[j++] = c;
    }
    while (j && n[j - 1] == '_') {
        j--;
    }
    n[j] = 0;
    if (!j || isdigit((unsigned char)n[0])) {
        n = fmt("n%s", n);
    }
    for (base = n, i = 1;; i++) {
        l = fmt("%s", n);
        for (j = 0; l[j]; j++) {
            l[j] = (char)tolower((unsigned char)l[j]);
        }
        for (res = 0; reserved[res] && strcmp(reserved[res], l); res++)
            ;
        if (!reserved[res] && !is_used(l)) {
            break;
        }
        n = reserved[res] ? fmt("%s_sig", base) : fmt("%s_%d", base, i + 1);
        if (reserved[res]) {
            base = n;
        }
    }
    used = realloc(used, (size_t)(nused + 1) * sizeof *used);
    if (!used) {
        fprintf(stderr, "vhdlcomp: out of memory\n");
        exit(EXIT_FAILURE);
    }
    used[nused++] = l;
    return n;
}

static Sym *find_in(Scope *sc, const char *name) {
    Sym *y;
    for (y = sc->syms; y; y = y->next) {
        if (!strcmp(y->name, name)) {
            return y;
        }
    }
    return NULL;
}

static Sym *find(Scope *sc, const char *name, int line) {
    Scope *s;
    for (s = sc; s; s = s->up) {
        Sym *y = find_in(s, name);
        if (y) {
            return y;
        }
    }
    fatal(MSG_VHDL_ERR_NAME, src_name, line, name);
    return NULL;
}

static Sym *new_sym(Scope *sc, int k, const char *name, int line) {
    Sym *y = zalloc(sizeof *y);
    if (find_in(sc, name)) {
        unsup(line, fmt("%s, twice", name));
    }
    y->k = k;
    y->name = name;
    if (sc->last) {
        sc->last->next = y;
    } else {
        sc->syms = y;
    }
    sc->last = y;
    return y;
}

// ----------------------------------------------------------------------------
// what an expression is worth when it is a constant -------------------------------
// ----------------------------------------------------------------------------

static u64 cut(u64 v, int w) {
    return w >= 64 ? v : v & (((u64)1 << w) - 1);
}
static i64 as_signed(u64 v, int w) {
    if (w >= 64) {
        return (i64)v;
    }
    v = cut(v, w);
    return (v >> (w - 1)) & 1 ? (i64)(v | ~(((u64)1 << w) - 1)) : (i64)v;
}
static u64 extend(Val a, int w, int s) {
    return cut(s ? (u64)as_signed(a.v, a.w) : a.v, w);
}

static void size(Expr *e, Scope *sc, int *w, int *s);
static Val eval(Expr *e, Scope *sc);
static Val eval_at(Expr *e, Scope *sc, int w, int s);
static Val eval_to(Expr *e, Scope *sc, int w);

// the function a call names, and the scope it is declared in
static Sym *function_of(Expr *e, Scope *sc) {
    Sym *y = find(e->pkg ? pkg_scope(e->pkg, e->line) : sc, e->t, e->line);
    if (y->k != Y_FUNC) {
        unsup(e->line, e->t);
    }
    return y;
}

static int cint(Expr *e, Scope *sc) {
    Val v = eval(e, sc);
    return (int)(v.s ? as_signed(v.v, v.w) : (i64)v.v);
}

// the net, constant or element a name with its indices and scopes means:
// the symbol, *mem the index of a memory's word and *rest what selects bits
static Sym *resolve(Expr *e, Scope *sc, Expr **mem, Expr **rest) {
    Sym *y;
    *mem = NULL;
    *rest = NULL;
    if (e->k == E_ID) {
        return find(sc, e->t, e->line);
    }
    if (e->k == E_PKG) {
        return resolve(e->a, pkg_scope(e->t, e->line), mem, rest);
    }
    if (e->k == E_DOT) { // scope.name or scope[i].name
        Expr *b = e->a;
        const char *n;
        if (b->k == E_IDX) {
            if (b->a->k != E_ID) {
                unsup(e->line, "a name in a scope of a scope");
            }
            n = fmt("%s[%d]", b->a->t, cint(b->b, sc));
        } else if (b->k == E_ID) {
            n = b->t;
        } else {
            unsup(e->line, "a name in a scope of a scope");
            return NULL;
        }
        y = find(sc, n, e->line);
        if (y->k != Y_SCOPE) {
            unsup(e->line, n);
        }
        y = find_in(y->sc, e->t);
        if (!y) {
            fatal(MSG_VHDL_ERR_NAME, src_name, e->line, e->t);
        }
        return y;
    }
    if (e->k == E_IDX || e->k == E_RANGE || e->k == E_PLUS || e->k == E_MINUS) {
        Expr *m, *r;
        y = resolve(e->a, sc, &m, &r);
        if (r) {
            unsup(e->line, "a select of a select");
        }
        if (y->k == Y_NET && y->depth && !m) {
            if (e->k != E_IDX) {
                unsup(e->line, "a range of a memory");
            }
            *mem = e->b;
            return y;
        }
        *mem = m;
        *rest = e;
        return y;
    }
    unsup(e->line, "a select of an expression");
    return NULL;
}

static int is_sel(Expr *e) {
    return e->k == E_ID || e->k == E_DOT || e->k == E_IDX || e->k == E_RANGE || e->k == E_PLUS ||
           e->k == E_MINUS;
}

// the width of a select
static int sel_width(Expr *r, Scope *sc) {
    if (r->k == E_IDX) {
        return 1;
    }
    if (r->k == E_RANGE) {
        int d = cint(r->b, sc) - cint(r->c, sc);
        return (d < 0 ? -d : d) + 1;
    }
    return cint(r->c, sc);
}

static int is_cmp(const char *t) {
    return !strcmp(t, "<") || !strcmp(t, "<=") || !strcmp(t, ">") || !strcmp(t, ">=") ||
           !strcmp(t, "==") || !strcmp(t, "!=") || !strcmp(t, "===") || !strcmp(t, "!==");
}
static int is_logic(const char *t) {
    return !strcmp(t, "&&") || !strcmp(t, "||");
}
static int is_shift(const char *t) {
    return !strcmp(t, "<<") || !strcmp(t, ">>") || !strcmp(t, "<<<") || !strcmp(t, ">>>");
}

// the width and the sign of an expression by itself (1364-2005, 5.4 and 5.5)
static void size(Expr *e, Scope *sc, int *w, int *s) {
    int wa, sa, wb, sb;
    Expr *x, *m, *r;
    Sym *y;
    *w = 1;
    *s = 0;
    switch (e->k) {
    case E_NUM:
        *w = e->w;
        *s = e->s;
        return;
    case E_STR:
        *w = 8;
        return;
    case E_FILL:
        return;
    case E_PKG:
        size(e->a, pkg_scope(e->t, e->line), w, s);
        return;
    case E_CAST:
        size(e->b, sc, w, s);
        *w = cint(e->a, sc);
        if (*w < 1) {
            unsup(e->line, "a cast to no bits");
        }
        return;
    case E_ID:
    case E_DOT:
    case E_IDX:
    case E_RANGE:
    case E_PLUS:
    case E_MINUS:
        y = resolve(e, sc, &m, &r);
        if (r) {
            *w = sel_width(r, sc);
            return;
        }
        if (y->k == Y_NET) {
            *w = y->w;
            *s = y->s;
            return;
        }
        if (y->k == Y_CONST || y->k == Y_VAR) {
            *w = y->val.w;
            *s = y->val.s;
            return;
        }
        unsup(e->line, y->name);
        return;
    case E_UN:
        if (strcmp(e->t, "-") && strcmp(e->t, "+") && strcmp(e->t, "~")) {
            return;
        }
        size(e->a, sc, w, s);
        return;
    case E_BIN:
        if (is_cmp(e->t) || is_logic(e->t)) {
            return;
        }
        size(e->a, sc, &wa, &sa);
        if (is_shift(e->t)) {
            *w = wa;
            *s = sa;
            return;
        }
        size(e->b, sc, &wb, &sb);
        *w = wa > wb ? wa : wb;
        *s = sa && sb;
        return;
    case E_TER:
        size(e->a, sc, &wa, &sa);
        size(e->b, sc, &wb, &sb);
        *w = wa > wb ? wa : wb;
        *s = sa && sb;
        return;
    case E_CAT:
        for (*w = 0, x = e->a; x; x = x->next) {
            size(x, sc, &wa, &sa);
            *w += wa;
        }
        return;
    case E_REP:
        size(e->b, sc, &wa, &sa);
        *w = wa * cint(e->a, sc);
        if (*w < 0) {
            unsup(e->line, "a negative replication");
        }
        return;
    case E_CALL:
        if (!strcmp(e->t, "$signed") || !strcmp(e->t, "$unsigned")) {
            size(e->a, sc, w, s);
            *s = e->t[1] == 's';
            return;
        }
        if (!strcmp(e->t, "$clog2")) {
            *w = 32;
            *s = 1;
            return;
        }
        y = function_of(e, sc);
        if (e->pkg) {
            sc = pkg_scope(e->pkg, e->line);
        }
        *w = y->fn->integer ? 32 : y->fn->m ? cint(y->fn->m, sc) - cint(y->fn->l, sc) + 1 : 1;
        *s = y->fn->s;
        return;
    }
}

// 1 when no net is in the expression
static int is_const(Expr *e, Scope *sc) {
    Expr *x, *m, *r;
    Sym *y;
    switch (e->k) {
    case E_NUM:
    case E_STR:
    case E_FILL:
        return 1;
    case E_PKG:
        return is_const(e->a, pkg_scope(e->t, e->line));
    case E_CAST:
        return is_const(e->b, sc);
    case E_ID:
    case E_DOT:
    case E_IDX:
    case E_RANGE:
    case E_PLUS:
    case E_MINUS:
        y = resolve(e, sc, &m, &r);
        if (y->k == Y_VAR && !y->bound) {
            unsup(e->line, fmt("%s outside its loop", y->name));
        }
        return (y->k == Y_CONST || y->k == Y_VAR) &&
               (!r || (is_const(r->b, sc) && (!r->c || is_const(r->c, sc))));
    case E_UN:
        return is_const(e->a, sc);
    case E_BIN:
        return is_const(e->a, sc) && is_const(e->b, sc);
    case E_TER:
        if (!is_const(e->c, sc)) {
            return 0;
        }
        return is_const(eval(e->c, sc).v ? e->a : e->b, sc);
    case E_REP:
        return is_const(e->b, sc);
    case E_CAT:
    case E_CALL:
        for (x = e->a; x; x = x->next) {
            if (!is_const(x, sc)) {
                return 0;
            }
        }
        return 1;
    }
    return 0;
}

static void run(Stmt *st, Scope *sc);
static int returned; // the function being run has met a return

static Val call(Expr *e, Scope *sc) {
    Sym *f, *y, *ret;
    Item *i;
    Expr *a;
    Val v;
    int w, s, outer = returned;
    if (!strcmp(e->t, "$clog2")) {
        v = eval(e->a, sc);
        v.v = (u64)clog2(v.v);
        v.w = 32;
        v.s = 1;
        return v;
    }
    if (!strcmp(e->t, "$signed") || !strcmp(e->t, "$unsigned")) {
        v = eval(e->a, sc);
        v.s = e->t[1] == 's';
        return v;
    }
    f = function_of(e, sc);
    size(e, sc, &w, &s);
    Scope *in = zalloc(sizeof *in);
    for (in->up = e->pkg ? pkg_scope(e->pkg, e->line) : sc; in->up->up && !find_in(in->up, e->t);
         in->up = in->up->up)
        ; // where the function is declared
    ret = new_sym(in, Y_VAR, f->fn->name, e->line);
    ret->val.w = w;
    ret->val.s = s;
    ret->bound = 1;
    for (a = e->a, i = f->fn->a; i; i = i->next) {
        y = new_sym(in, Y_VAR, i->name, i->line);
        y->val.w = i->integer ? 32 : i->m ? cint(i->m, in) - cint(i->l, in) + 1 : 1;
        y->val.s = i->s;
        if (i->dir) {
            if (!a) {
                unsup(e->line, e->t);
            }
            v = eval_to(a, sc, y->val.w);
            y->val.v = extend(v, y->val.w, v.s);
            y->bound = 1;
            a = a->next;
        }
    }
    returned = 0;
    run(f->fn->st, in);
    returned = outer;
    return ret->val;
}

static Val eval(Expr *e, Scope *sc) {
    int w, s;
    size(e, sc, &w, &s);
    return eval_at(e, sc, w, s);
}

// the constant e as the right side of an assignment to w bits, at the width
// it is computed in; over 64 bits only a '0 or a '1 looks at w
static Val eval_to(Expr *e, Scope *sc, int w) {
    int we, se;
    size(e, sc, &we, &se);
    if (e->k == E_FILL) {
        return eval_at(e, sc, w, 0);
    }
    return eval_at(e, sc, w > we && w <= 64 ? w : we, se);
}

// the constant e in a context of width w and sign s
static Val eval_at(Expr *e, Scope *sc, int w, int s) {
    Val v = {0, w, s}, a, b;
    Expr *x, *m, *r;
    Sym *y;
    int wa, sa, wb, sb, i, n;
    const char *t = e->t;
    if (w > 64 && e->k != E_NUM && e->k != E_ID && e->k != E_FILL && e->k != E_PKG) {
        unsup(e->line, "a constant over 64 bits");
    }
    switch (e->k) {
    case E_STR:
        return v;
    case E_FILL:
        v.v = e->v ? cut(~(u64)0, w) : 0;
        v.s = s || w > 64; // the bits over 64 are the sign's
        return v;
    case E_PKG:
        return eval_at(e->a, pkg_scope(e->t, e->line), w, s);
    case E_CAST:
        n = cint(e->a, sc);
        a = eval_to(e->b, sc, n);
        a.v = extend(a, n, a.s);
        a.w = n;
        v.v = extend(a, w, s);
        return v;
    case E_NUM:
        a.v = e->v;
        a.w = e->w;
        a.s = e->s;
        v.v = extend(a, w, s);
        return v;
    case E_ID:
    case E_DOT:
    case E_IDX:
    case E_RANGE:
    case E_PLUS:
    case E_MINUS:
        y = resolve(e, sc, &m, &r);
        if (y->k != Y_CONST && !(y->k == Y_VAR && y->bound)) {
            unsup(e->line, fmt("%s, not a constant here", y->name));
        }
        a = y->val;
        if (r) {
            i = cint(r->k == E_RANGE ? r->c : r->b, sc);
            n = sel_width(r, sc);
            if (r->k == E_MINUS) {
                i -= n - 1;
            }
            a.v = (i < 0 || i >= y->val.w) ? 0 : cut(cut(a.v, a.w) >> i, n);
            a.w = n;
            a.s = 0;
        }
        v.v = extend(a, w, s);
        return v;
    case E_UN:
        if (!strcmp(t, "-") || !strcmp(t, "+") || !strcmp(t, "~")) {
            a = eval_at(e->a, sc, w, s);
            v.v = cut(*t == '-' ? 0 - a.v : *t == '~' ? ~a.v : a.v, w);
            return v;
        }
        a = eval(e->a, sc);
        a.v = cut(a.v, a.w);
        if (!strcmp(t, "!") || !strcmp(t, "~|")) {
            v.v = a.v == 0;
        } else if (!strcmp(t, "|")) {
            v.v = a.v != 0;
        } else if (!strcmp(t, "&")) {
            v.v = a.v == cut(~(u64)0, a.w);
        } else if (!strcmp(t, "~&")) {
            v.v = a.v != cut(~(u64)0, a.w);
        } else {
            for (i = 0; i < a.w && i < 64; i++) {
                v.v ^= (a.v >> i) & 1;
            }
            if (t[0] == '~' || t[1] == '~') {
                v.v ^= 1;
            }
        }
        return v;
    case E_BIN:
        if (is_logic(t)) {
            a = eval(e->a, sc);
            b = eval(e->b, sc);
            v.v = *t == '&' ? (a.v && b.v) : (a.v || b.v);
            return v;
        }
        if (is_cmp(t)) {
            int lt, eq;
            size(e->a, sc, &wa, &sa);
            size(e->b, sc, &wb, &sb);
            wa = wa > wb ? wa : wb;
            sa = sa && sb;
            a = eval_at(e->a, sc, wa, sa);
            b = eval_at(e->b, sc, wa, sa);
            lt = sa ? as_signed(a.v, wa) < as_signed(b.v, wa) : a.v < b.v;
            eq = a.v == b.v;
            v.v = *t == '='   ? eq
                  : *t == '!' ? !eq
                  : *t == '<' ? (lt || (t[1] && eq))
                              : (!lt && (t[1] || !eq));
            return v;
        }
        a = eval_at(e->a, sc, w, s);
        if (is_shift(t)) {
            u64 k;
            b = eval(e->b, sc);
            k = b.v;
            if (*t == '<') {
                v.v = k >= 64 ? 0 : cut(a.v << k, w);
            } else if (t[2] && s) {
                v.v = cut((u64)(as_signed(a.v, w) >> (k > 63 ? 63 : k)), w);
            } else {
                v.v = k >= 64 ? 0 : a.v >> k;
            }
            return v;
        }
        b = eval_at(e->b, sc, w, s);
        switch (*t) {
        case '+':
            v.v = a.v + b.v;
            break;
        case '-':
            v.v = a.v - b.v;
            break;
        case '&':
            v.v = a.v & b.v;
            break;
        case '|':
            v.v = a.v | b.v;
            break;
        case '^':
            v.v = a.v ^ b.v;
            if (t[1]) {
                v.v = ~v.v;
            }
            break;
        case '~':
            v.v = ~(a.v ^ b.v);
            break;
        case '*':
            if (!t[1]) {
                v.v = a.v * b.v;
                break;
            }
            for (v.v = 1; b.v; b.v--) {
                v.v *= a.v;
            }
            break;
        default:
            if (!b.v) {
                unsup(e->line, "a constant divided by zero");
            }
            if (s) {
                i64 p = as_signed(a.v, w), q = as_signed(b.v, w);
                v.v = q == -1 ? (*t == '/' ? 0 - (u64)p : 0) : (u64)(*t == '/' ? p / q : p % q);
            } else {
                v.v = *t == '/' ? a.v / b.v : a.v % b.v;
            }
        }
        v.v = cut(v.v, w);
        return v;
    case E_TER:
        return eval_at(eval(e->c, sc).v ? e->a : e->b, sc, w, s);
    case E_CAT:
        for (a.v = 0, a.w = 0, x = e->a; x; x = x->next) {
            b = eval(x, sc);
            a.v = b.w >= 64 ? b.v : (a.v << b.w) | cut(b.v, b.w);
            a.w += b.w;
        }
        a.s = 0;
        v.v = a.w ? extend(a, w, 0) : 0;
        return v;
    case E_REP:
        n = cint(e->a, sc);
        b = n > 0 ? eval(e->b, sc) : v;
        for (a.v = 0, a.w = 0, i = 0; i < n; i++) {
            a.v = b.w >= 64 ? b.v : (a.v << b.w) | cut(b.v, b.w);
            a.w += b.w;
        }
        a.s = 0;
        v.v = a.w ? extend(a, w, 0) : 0;
        return v;
    case E_CALL:
        a = call(e, sc);
        v.v = extend(a, w, s);
        return v;
    }
    return v;
}

// one step of a for: the value its variable starts from, or moves to
static void for_set(Stmt *a, Scope *sc) {
    Sym *y;
    Val v;
    if (a->lhs->k != E_ID) {
        unsup(a->line, "for");
    }
    y = find(sc, a->lhs->t, a->line);
    if (y->k != Y_VAR) {
        unsup(a->line, "for");
    }
    v = eval(a->rhs, sc);
    y->val.v = extend(v, y->val.w, v.s);
    y->bound = 1;
}

static Scope *sub_scope(Scope *sc, const char *name, const char *prefix, int line);

// the scope of a loop: with its variable, when it declares one
static Scope *loop_scope(int own, const char *name, Scope *sc, int line) {
    Sym *y;
    if (!own) {
        return sc;
    }
    sc = sub_scope(sc, NULL, sc->prefix, line);
    y = new_sym(sc, Y_VAR, name, line);
    y->val.w = 32;
    y->val.s = 1;
    return sc;
}

static Scope *for_scope(Stmt *st, Scope *sc) {
    return loop_scope(st->own, st->a->lhs->t, sc, st->line);
}

#define MAX_TURNS 100000

// statements whose values are known now: a function's, or an initial's
static void run(Stmt *st, Scope *sc) {
    Stmt *x;
    Sym *y;
    Expr *m, *r;
    struct Arm *arm, *hit = NULL;
    Val v;
    int n;
    switch (st->k) {
    case S_NULL:
        return;
    case S_BLOCK:
        for (x = st->a; x && !returned; x = x->next) {
            run(x, sc);
        }
        return;
    case S_IF:
        if (eval(st->rhs, sc).v) {
            run(st->a, sc);
        } else if (st->b) {
            run(st->b, sc);
        }
        return;
    case S_FOR:
        sc = for_scope(st, sc);
        for (for_set(st->a, sc), n = 0; !returned && eval(st->rhs, sc).v; for_set(st->b, sc)) {
            if (++n > MAX_TURNS) {
                unsup(st->line, "a loop that does not end");
            }
            run(st->body, sc);
        }
        return;
    case S_CASE:
        v = eval(st->rhs, sc);
        for (arm = st->arms; arm && !(hit && hit->labels); arm = arm->next) {
            Expr *l;
            if (!arm->labels) {
                hit = arm;
                continue;
            }
            for (l = arm->labels; l; l = l->next) {
                if (eval(l, sc).v == v.v) {
                    hit = arm;
                    break;
                }
            }
        }
        if (hit) {
            run(hit->s, sc);
        }
        return;
    case S_ASSIGN:
    case S_RETURN:
        y = resolve(st->lhs, sc, &m, &r);
        if (r) {
            unsup(st->line, "a constant's bits written");
        }
        returned = st->k == S_RETURN;
        v = eval_to(st->rhs, sc, y->k == Y_NET ? y->w : y->val.w);
        if (y->k == Y_VAR) {
            y->val.v = extend(v, y->val.w, v.s);
            y->bound = 1;
            return;
        }
        if (y->k != Y_NET) {
            unsup(st->line, y->name);
        }
        v.v = extend(v, y->w, v.s);
        v.s = y->w > 64 && v.s;
        v.w = y->w;
        if (!m) {
            y->init = v;
            y->has_init = 1;
            return;
        }
        n = cint(m, sc) - y->dbase;
        if (n < 0 || n >= y->depth) {
            return;
        }
        if (!y->minit) {
            y->minit = zalloc((size_t)y->depth * sizeof *y->minit);
            y->mset = zalloc((size_t)y->depth);
        }
        y->minit[n] = v;
        y->mset[n] = 1;
        return;
    }
}

// ----------------------------------------------------------------------------
// the expressions in VHDL ----------------------------------------------------------
// ----------------------------------------------------------------------------
// A value of one bit is a std_logic, a wider one an unsigned of that width.

static Sym **sens;
static int nsens; // the nets read by the process being written

static void reads(Sym *y) {
    int i;
    y->read = 1;
    if (y->as_var) {
        return;
    }
    for (i = 0; i < nsens; i++) {
        if (sens[i] == y) {
            return;
        }
    }
    sens = realloc(sens, (size_t)(nsens + 1) * sizeof *sens);
    if (!sens) {
        fprintf(stderr, "vhdlcomp: out of memory\n");
        exit(EXIT_FAILURE);
    }
    sens[nsens++] = y;
}

static const char *net_name(Sym *y) {
    return y->as_var ? fmt("v_%s", y->vn) : y->outer ? fmt("%s_i", y->vn) : y->vn;
}

// w bits of the value v
static const char *lit(u64 v, int w, int s) {
    char *b;
    int i;
    if (w == 1) {
        return v & 1 ? "'1'" : "'0'";
    }
    if (w > 64) {
        if (s && (v >> 63)) {
            return fmt("sx(X\"%016llx\", %d)", (unsigned long long)v, w);
        }
        return v ? fmt("zx(X\"%016llx\", %d)", (unsigned long long)v, w) : fmt("zx('0', %d)", w);
    }
    v = cut(v, w);
    if (w % 4 == 0) {
        return fmt("X\"%0*llx\"", w / 4, (unsigned long long)v);
    }
    b = zalloc((size_t)w + 3);
    b[0] = '"';
    for (i = 0; i < w; i++) {
        b[1 + i] = ((v >> (w - 1 - i)) & 1) ? '1' : '0';
    }
    b[w + 1] = '"';
    return b;
}
static int is_lit(const char *s) {
    return s[0] == '"' || (s[0] == 'X' && s[1] == '"');
}

// x, of width w, at the width to: extended with its sign or with zeros, or cut
static const char *fit(const char *x, int w, int to, int s) {
    if (w == to) {
        return x;
    }
    if (to < w) {
        return to == 1 ? fmt("lsb(%s)", x) : fmt("resize(%s, %d)", x, to);
    }
    if (is_lit(x)) {
        x = fmt("unsigned'(%s)", x);
    }
    return fmt("%s(%s, %d)", s ? "sx" : "zx", x, to);
}

static const char *ex(Expr *e, Scope *sc, int w, int s, int to);
static const char *self(Expr *e, Scope *sc) {
    int w, s;
    size(e, sc, &w, &s);
    return ex(e, sc, w, s, w);
}
static const char *cond(Expr *e, Scope *sc);

// an index: the net's value as a natural, no wider than bits
static const char *index_of(Expr *e, Scope *sc, int bits) {
    int w, s;
    if (bits < 1) {
        return "0";
    }
    size(e, sc, &w, &s);
    if (w == 1) {
        return fmt("b2i(%s)", self(e, sc));
    }
    if (w > bits) {
        return bits == 1 ? fmt("b2i(%s)", ex(e, sc, w, s, 1))
                         : fmt("to_integer(%s)", ex(e, sc, w, s, bits));
    }
    return fmt("to_integer(%s)", self(e, sc));
}

// the place of bit i of a net, from its right end
static int bit_pos(Sym *y, int i) {
    return y->up ? y->base - i : i - y->base;
}

// Verilog drops a write past the end of a memory, so the assignment goes under
// this condition (NULL: none).
static const char *guard;

// the word of a memory a select names, or the net
static const char *word_name(Sym *y, Expr *m, Scope *sc, int write) {
    const char *a;
    int w, s, b;
    if (!m) {
        return net_name(y);
    }
    if (is_const(m, sc)) {
        int i = cint(m, sc) - y->dbase;
        if (i < 0 || i >= y->depth) {
            unsup(m->line, fmt("%s, past its end", y->name));
        }
        return fmt("%s(%d)", net_name(y), i);
    }
    if (y->dbase) {
        unsup(m->line, fmt("%s, a memory that does not start at 0", y->name));
    }
    // An address of b bits can go past the end of a memory that is not of 2**b
    // words. The memory keeps the size it has in the Verilog, since in LUTs
    // each word costs area, and the functions word and inside keep a
    // simulation from stopping there; a synthesis sees only the address.
    b = clog2((u64)y->depth);
    size(m, sc, &w, &s);
    if (write && w > b) {
        guard = w == 1 ? fmt("%s = '0'", self(m, sc)) : fmt("%s < %d", self(m, sc), 1 << b);
    }
    if (w < b || y->depth == 1 << b) {
        return fmt("%s(%s)", net_name(y), index_of(m, sc, b));
    }
    a = ex(m, sc, w, s, b);
    if (!write) {
        return fmt("%s(to_integer(word(%s, %d)))", net_name(y), a, y->depth);
    }
    guard = guard ? fmt("%s and inside(%s, %d)", guard, a, y->depth)
                  : fmt("inside(%s, %d)", a, y->depth);
    return fmt("%s(to_integer(%s))", net_name(y), a);
}

// a net or a part of it as it is; *w its width
static const char *leaf(Expr *e, Scope *sc, int *w, int *s) {
    Expr *m, *r;
    Sym *y = resolve(e, sc, &m, &r);
    const char *n;
    int i, k;
    if (y->k == Y_CONST && r && r->k == E_IDX) { // a constant's bit, chosen by a net
        size(e, sc, w, s);
        return fmt("bit_at(%s, %s)",
                   y->val.w == 1 ? lit(y->val.v, 1, 0)
                                 : fmt("unsigned'(%s)", lit(y->val.v, y->val.w, 0)),
                   self(r->b, sc));
    }
    if (y->k != Y_NET) {
        unsup(e->line, y->name);
    }
    reads(y);
    if (y->depth && !m) {
        unsup(e->line, fmt("the whole memory %s", y->name));
    }
    size(e, sc, w, s);
    n = word_name(y, m, sc, 0);
    if (!r) {
        return n;
    }
    if (r->k == E_IDX && !is_const(r->b, sc)) {
        int iw, is_;
        size(r->b, sc, &iw, &is_);
        if (y->w == 1) {
            return fmt("bit_at(%s, %s)", n, self(r->b, sc));
        }
        if (y->base == 0 && !y->up && iw < 31 && (1 << iw) <= y->w) {
            return fmt("%s(%s)", n, index_of(r->b, sc, iw));
        }
        if (y->base || y->up) {
            unsup(e->line, "a bit of a net that does not start at 0");
        }
        return fmt("bit_at(%s, %s)", n, self(r->b, sc));
    }
    if (r->k == E_PLUS && !is_const(r->b, sc)) {
        if (y->base || y->up) {
            unsup(e->line, "a part of a net that does not start at 0");
        }
        return y->w == 1 ? fit(n, 1, *w, 0)
                         : fit(fmt("shr(%s, %s)", n, self(r->b, sc)), y->w, *w, 0);
    }
    if (r->k == E_MINUS && !is_const(r->b, sc)) {
        unsup(e->line, "-: with a net");
    }
    // constant bits k+i-1 .. i
    k = *w;
    i = bit_pos(y, cint(r->k == E_RANGE ? r->c : r->b, sc));
    if (r->k == E_MINUS) {
        i -= k - 1;
    }
    if (y->up && r->k != E_IDX) {
        unsup(e->line, "a part of a net numbered upwards");
    }
    if (i < 0) {
        unsup(e->line, fmt("bits before the first of %s", y->name));
    }
    if (i == 0 && k == y->w) {
        return n;
    }
    if (i >= y->w) {
        return lit(0, k, 0); // past the end: x in Verilog, 0 here
    }
    if (i + k > y->w) {
        int in = y->w - i;
        const char *p = y->w == 1 ? n
                        : in == 1 ? fmt("%s(%d)", n, i)
                                  : fmt("%s(%d downto %d)", n, i + in - 1, i);
        return fit(p, in, k, 0);
    }
    return k == 1 ? fmt("%s(%d)", n, i) : fmt("%s(%d downto %d)", n, i + k - 1, i);
}

// x as a signed
static const char *sg(const char *x) {
    return fmt(is_lit(x) ? "signed'(%s)" : "signed(%s)", x);
}

// the comparison a t b, a VHDL condition
static const char *compare(Expr *e, Scope *sc) {
    int wa, sa, wb, sb, w, s;
    const char *a, *b, *t = e->t;
    size(e->a, sc, &wa, &sa);
    size(e->b, sc, &wb, &sb);
    w = wa > wb ? wa : wb;
    s = sa && sb;
    if (w == 1 && (*t == '<' || *t == '>')) {
        w = 2;
    } // of one bit there is only = in VHDL
    a = ex(e->a, sc, w, s, w);
    b = ex(e->b, sc, w, s, w);
    t = *t == '=' ? "=" : *t == '!' ? "/=" : t;
    if (s && (*t == '<' || *t == '>')) {
        a = sg(a);
        b = sg(b);
    } else if (is_lit(a)) {
        a = fmt("unsigned'(%s)", a);
    }
    return fmt("%s %s %s", a, t, b);
}

// e as a VHDL condition: true when it is not 0
static const char *cond(Expr *e, Scope *sc) {
    int w, s;
    if (e->k == E_BIN && !is_const(e, sc)) {
        if (is_logic(e->t)) {
            int and = *e->t == '&', ca = is_const(e->a, sc), cb = is_const(e->b, sc);
            if (ca || cb) { // a constant side decides, or is not there
                int v = eval(ca ? e->a : e->b, sc).v != 0;
                if (v == and) {
                    return cond(ca ? e->b : e->a, sc);
                }
                return v ? "true" : "false";
            }
            return fmt("(%s) %s (%s)", cond(e->a, sc), and ? "and" : "or", cond(e->b, sc));
        }
        if (is_cmp(e->t)) {
            return compare(e, sc);
        }
    }
    if (is_const(e, sc)) {
        return eval(e, sc).v ? "true" : "false";
    }
    if (e->k == E_UN && !strcmp(e->t, "!")) {
        return fmt("not (%s)", cond(e->a, sc));
    }
    size(e, sc, &w, &s);
    return fmt("%s = '1'", w == 1 ? self(e, sc) : fmt("any(%s)", self(e, sc)));
}

// c as a std_logic
static const char *bit_of(Expr *e, Scope *sc) {
    const char *c = cond(e, sc);
    size_t n = strlen(c);
    if (!strcmp(c, "true")) {
        return "'1'";
    }
    if (!strcmp(c, "false")) {
        return "'0'";
    }
    // "x = '1'" is x itself when nothing else is there
    if (n > 6 && !strcmp(c + n - 6, " = '1'") &&
        !(e->k == E_BIN && (is_logic(e->t) || is_cmp(e->t))) && !(e->k == E_UN && *e->t == '!')) {
        return fmt("%.*s", (int)(n - 6), c);
    }
    return fmt("b2s(%s)", c);
}

static const char *concat(Expr *e, Scope *sc, int *total) {
    Buf b = {0};
    Expr *x;
    const char *only = NULL;
    int w, s, n = 0;
    *total = 0;
    for (x = e->a; x; x = x->next) {
        const char *p;
        size(x, sc, &w, &s);
        if (!w) {
            continue; // {0{...}}
        }
        p = ex(x, sc, w, s, w);
        *total += w;
        only = p;
        add(&b, "%s%s", n++ ? " & " : "", p);
    }
    return n == 1 ? only : fmt("unsigned'(%s)", text_of(&b));
}

static const char *paren(const char *t) {
    return fmt("(%s)", t);
}

// The expression e in a context of width w and sign s, and of it the low `to`
// bits. An operation whose low bits come from the low bits of its operands is
// written at `to` bits.
static const char *ex(Expr *e, Scope *sc, int w, int s, int to) {
    const char *t = e->t, *a, *b;
    int wa, sa, wb, sb;
    if (e->k == E_FILL) {
        return lit(e->v ? ~(u64)0 : 0, to, 1);
    }
    if (is_const(e, sc)) {
        if (w <= 64 || e->k == E_NUM || e->k == E_ID) {
            return lit(eval_at(e, sc, w, s).v, to, s);
        }
        size(e, sc, &wa, &sa);
        if (wa <= 64) {
            Val v = eval(e, sc);
            return lit(extend(v, 64, s), to, s);
        }
    }
    switch (e->k) {
    case E_ID:
    case E_DOT:
    case E_IDX:
    case E_RANGE:
    case E_PLUS:
    case E_MINUS:
        a = leaf(e, sc, &wa, &sa);
        if (to < wa && (e->k == E_ID || e->k == E_DOT)) {
            return to == 1 ? fmt("%s(0)", a) : fmt("%s(%d downto 0)", a, to - 1);
        }
        return fit(a, wa, to, s);
    case E_CALL:
        if (strcmp(t, "$signed") && strcmp(t, "$unsigned")) {
            unsup(e->line, fmt("%s of a net", t));
        }
        size(e->a, sc, &wa, &sa);
        return fit(ex(e->a, sc, wa, sa, to < wa ? to : wa), to < wa ? to : wa, to, s);
    case E_CAST:
        size(e->b, sc, &wa, &sa);
        wb = cint(e->a, sc);
        return fit(ex(e->b, sc, wb > wa ? wb : wa, sa, to < wb ? to : wb), to < wb ? to : wb, to,
                   s);
    case E_CAT:
        a = concat(e, sc, &wa);
        if (!wa) {
            return lit(0, to, 0);
        }
        return fit(a, wa, to, 0);
    case E_REP:
        size(e->b, sc, &wa, &sa);
        wb = cint(e->a, sc);
        if (wa * wb == 0) {
            return lit(0, to, 0);
        }
        a = self(e->b, sc);
        if (wb > 1) {
            a = fmt("rep(%s, %d)", a, wb);
        }
        return fit(a, wa * wb, to, 0);
    case E_TER:
        if (is_const(e->c, sc)) {
            return ex(eval(e->c, sc).v ? e->a : e->b, sc, w, s, to);
        }
        a = ex(e->a, sc, w, s, to);
        b = ex(e->b, sc, w, s, to);
        return fmt("sel(%s, %s, %s)", cond(e->c, sc), a, b);
    case E_UN:
        if (!strcmp(t, "+")) {
            return ex(e->a, sc, w, s, to);
        }
        if (!strcmp(t, "~")) {
            return fmt("(not %s)", ex(e->a, sc, w, s, to));
        }
        if (!strcmp(t, "-")) {
            return to == 1 ? ex(e->a, sc, w, s, 1) : fmt("(0 - %s)", ex(e->a, sc, w, s, to));
        }
        if (!strcmp(t, "!")) {
            return fit(bit_of(e, sc), 1, to, 0);
        }
        size(e->a, sc, &wa, &sa);
        a = self(e->a, sc);
        if (wa > 1) {
            a = fmt("%s(%s)", strchr(t, '&') ? "every" : strchr(t, '|') ? "any" : "parity", a);
        }
        if (strchr(t, '~')) {
            a = fmt("(not %s)", a);
        }
        return fit(a, 1, to, 0);
    case E_BIN:
        if (is_logic(t) || is_cmp(t)) {
            return fit(bit_of(e, sc), 1, to, 0);
        }
        if (is_shift(t)) {
            int k = is_const(e->b, sc) ? (int)eval(e->b, sc).v : -1, left = *t == '<',
                arith = !left && t[2] && s;
            int at = left ? to : w;
            if (k == 0) {
                return ex(e->a, sc, w, s, to);
            }
            a = ex(e->a, sc, w, s, at);
            if (at == 1) { // one bit: it stays, or a 0 comes in
                if (arith) {
                    return a;
                }
                return k > 0 ? "'0'" : fmt("(%s and not %s)", a, bit_of(e->b, sc));
            }
            if (is_lit(a)) {
                a = fmt("unsigned'(%s)", a);
            }
            if (k > 0) {
                if (k >= at && !arith) {
                    return lit(0, to, 0);
                }
                a = arith ? fmt("unsigned(shift_right(%s, %d))", sg(a), k)
                          : fmt("shift_%s(%s, %d)", left ? "left" : "right", a, k);
            } else {
                a = fmt("%s(%s, %s)", left ? "shl" : arith ? "sar" : "shr", a, self(e->b, sc));
            }
            return fit(a, at, to, 0);
        }
        if (!strcmp(t, "*")) {
            // the operands at their own widths, so that a tool sees the
            // multiplier the Verilog has, and then the product at the context's
            size(e->a, sc, &wa, &sa);
            size(e->b, sc, &wb, &sb);
            if ((is_sel(e->a) || e->a->k == E_CALL || e->a->k == E_CAT) &&
                (is_sel(e->b) || e->b->k == E_CALL || e->b->k == E_CAT) && wa > 1 && wb > 1 &&
                !is_const(e->a, sc) && !is_const(e->b, sc)) {
                a = self(e->a, sc);
                b = self(e->b, sc);
                a = s ? fmt("unsigned(signed'(%s * %s))", sg(a), sg(b))
                      : paren(fmt("%s * %s", a, b));
                return fit(a, wa + wb, to, s);
            }
            a = ex(e->a, sc, w, s, to);
            b = ex(e->b, sc, w, s, to);
            if (to == 1) {
                return fmt("(%s and %s)", a, b);
            }
            if (is_lit(a)) {
                a = fmt("unsigned'(%s)", a);
            }
            return fmt("resize(%s * %s, %d)", a, b, to);
        }
        if (!strcmp(t, "/") && is_const(e->b, sc) && w > 1 && eval_at(e->b, sc, w, s).v) {
            // by a constant (NRM's gain); both languages cut towards zero
            a = ex(e->a, sc, w, s, w);
            b = lit(eval_at(e->b, sc, w, s).v, w, s);
            return fit(s ? fmt("unsigned(signed'(%s / %s))", sg(a), sg(b))
                         : fmt("(%s / unsigned'(%s))", a, b),
                       w, to, 0);
        }
        if (!strcmp(t, "/") || !strcmp(t, "%") || !strcmp(t, "**")) {
            unsup(e->line, fmt("%s of a net", t));
        }
        a = ex(e->a, sc, w, s, to);
        b = ex(e->b, sc, w, s, to);
        if (*t == '+' || *t == '-') {
            if (to == 1) {
                return fmt("(%s xor %s)", a, b);
            }
            if (is_lit(a)) {
                a = fmt("unsigned'(%s)", a);
            }
            return fmt("(%s %s %s)", a, t, b);
        }
        if (to == 1 &&
            (*t == '&' ||
             (*t == '|' && !t[1]))) { // with a constant bit: the other side, or the constant
            const char *zero = *t == '&' ? "'0'" : "'1'", *one = *t == '&' ? "'1'" : "'0'";
            if (!strcmp(a, zero) || !strcmp(b, zero)) {
                return zero;
            }
            if (!strcmp(a, one)) {
                return b;
            }
            if (!strcmp(b, one)) {
                return a;
            }
        }
        if (is_lit(a)) {
            a = fmt("unsigned'(%s)", a);
        }
        t = *t == '&' ? "and" : *t == '|' ? "or" : t[1] || *t == '~' ? "xnor" : "xor";
        if (!strcmp(t, "xnor")) {
            return fmt("(not (%s xor %s))", a, b);
        }
        return fmt("(%s %s %s)", a, t, b);
    }
    unsup(e->line, "an expression");
    return NULL;
}

// e as the right side of an assignment to w bits
static const char *assigned(Expr *e, Scope *sc, int w) {
    int we, se;
    const char *t;
    size_t i, n;
    int d = 0;
    size(e, sc, &we, &se);
    t = ex(e, sc, w > we ? w : we, se, w);
    // the parentheses around the whole of it say nothing
    n = strlen(t);
    if (t[0] == '(' && t[n - 1] == ')') {
        for (i = 0; i < n; i++) {
            if (t[i] == '(') {
                d++;
            } else if (t[i] == ')' && --d == 0) {
                break;
            }
        }
        if (i == n - 1) {
            return fmt("%.*s", (int)(n - 2), t + 1);
        }
    }
    return t;
}

// the left side of an assignment; *w its width
static const char *target(Expr *e, Scope *sc, int *w) {
    Expr *m, *r;
    Sym *y = resolve(e, sc, &m, &r);
    const char *n;
    int i, k;
    if (y->k != Y_NET) {
        unsup(e->line, y->name);
    }
    if (y->dir == 1) {
        unsup(e->line, fmt("the input %s written", y->name));
    }
    if (y->depth && !m) {
        unsup(e->line, fmt("the whole memory %s", y->name));
    }
    y->written = 1;
    n = word_name(y, m, sc, 1);
    *w = y->w;
    if (!r) {
        return n;
    }
    if (!is_const(r->b, sc)) {
        int iw, is_;
        size(r->b, sc, &iw, &is_);
        if (r->k != E_IDX || y->base || y->up || y->w == 1 || iw > 30 || (1 << iw) > y->w) {
            unsup(e->line, fmt("a part of %s written, chosen by a net", y->name));
        }
        *w = 1;
        return fmt("%s(%s)", n, index_of(r->b, sc, iw));
    }
    k = *w = sel_width(r, sc);
    i = bit_pos(y, cint(r->k == E_RANGE ? r->c : r->b, sc));
    if (r->k == E_MINUS) {
        i -= k - 1;
    }
    if (i < 0 || i + k > y->w) {
        unsup(e->line, fmt("bits past the end of %s written", y->name));
    }
    if (y->up && k > 1) {
        unsup(e->line, "a part of a net numbered upwards");
    }
    if (i == 0 && k == y->w) {
        return n;
    }
    return k == 1 ? fmt("%s(%d)", n, i) : fmt("%s(%d downto %d)", n, i + k - 1, i);
}

// ----------------------------------------------------------------------------
// the statements ------------------------------------------------------------------
// ----------------------------------------------------------------------------

static Buf decl, body; // the entity being written: its signals, its statements
static const char *type_of(int w) {
    return w == 1 ? "std_logic" : fmt("unsigned(%d downto 0)", w - 1);
}

static void pad(Buf *b, int n) {
    add(b, "%*s", 2 * n, "");
}

// a signal of the translation's own, for what VHDL-93 wants a name for
static const char *helper(const char *want, int w) {
    const char *n = vhdl_name(want);
    add(&decl, "  signal %s : %s;\n", n, type_of(w));
    return n;
}

static void put_assign(Buf *o, int in, Expr *lhs, Expr *rhs, Scope *sc, int line, int comb) {
    Expr *x;
    int w, s, total = 0, at;
    const char *l, *r;
    if (lhs->k == E_CAT) { // {a, b} = e
        if (o != &body || in != 1) {
            unsup(line, "{a, b} = e in a process");
        }
        for (x = lhs->a; x; x = x->next) {
            size(x, sc, &w, &s);
            total += w;
        }
        r = helper("parts", total);
        add(o, "  %s <= %s;\n", r, assigned(rhs, sc, total));
        for (at = total, x = lhs->a; x; x = x->next) {
            l = target(x, sc, &w);
            at -= w;
            if (w == 1) {
                add(o, "  %s <= %s(%d);\n", l, r, at);
            } else {
                add(o, "  %s <= %s(%d downto %d);\n", l, r, at + w - 1, at);
            }
        }
        return;
    }
    guard = NULL;
    l = target(lhs, sc, &w);
    if (guard) {
        if (o == &body) {
            unsup(line, "a memory written with no clock");
        }
        pad(o, in);
        add(o, "if %s then\n", guard);
        pad(o, in + 1);
        add(o, "%s %s %s;\n", l, comb ? ":=" : "<=", assigned(rhs, sc, w));
        pad(o, in);
        add(o, "end if;\n");
        return;
    }
    pad(o, in);
    // a choice at the top of a concurrent assignment reads as when/else
    if (o == &body && in == 1 && rhs->k == E_TER) {
        int we, se;
        size(rhs, sc, &we, &se);
        if (w > we) {
            we = w;
        }
        add(o, "%s <=", l);
        for (x = rhs; x->k == E_TER;) {
            const char *c = cond(x->c, sc);
            if (!strcmp(c, "true") || !strcmp(c, "false")) {
                x = *c == 't' ? x->a : x->b;
                continue;
            }
            add(o, " %s when %s else", ex(x->a, sc, we, se, w), c);
            x = x->b;
        }
        add(o, " %s;\n", ex(x, sc, we, se, w));
        return;
    }
    add(o, "%s %s %s;\n", l, comb ? ":=" : "<=", assigned(rhs, sc, w));
}

static void put_stmt(Buf *o, int in, Stmt *st, Scope *sc, int comb) {
    Stmt *x;
    struct Arm *arm, *def = NULL;
    int n, w, s, plain;
    switch (st->k) {
    case S_NULL:
        return;
    case S_BLOCK:
        for (x = st->a; x; x = x->next) {
            put_stmt(o, in, x, sc, comb);
        }
        return;
    case S_ASSIGN:
        if (st->nb == comb) {
            unsup(st->line, comb ? "<= in a combinational block" : "= in a clocked block");
        }
        put_assign(o, in, st->lhs, st->rhs, sc, st->line, comb);
        return;
    case S_IF:
        if (is_const(st->rhs, sc)) {
            if (eval(st->rhs, sc).v) {
                put_stmt(o, in, st->a, sc, comb);
            } else if (st->b) {
                put_stmt(o, in, st->b, sc, comb);
            }
            return;
        }
        pad(o, in);
        add(o, "if %s then\n", cond(st->rhs, sc));
        put_stmt(o, in + 1, st->a, sc, comb);
        while (st->b) {
            st = st->b;
            while (st->k == S_IF && is_const(st->rhs, sc)) {
                if (eval(st->rhs, sc).v) {
                    st = st->a;
                } else if (st->b) {
                    st = st->b;
                } else {
                    break;
                }
            }
            if (st->k == S_IF && is_const(st->rhs, sc)) {
                break;
            }
            pad(o, in);
            if (st->k != S_IF) {
                add(o, "else\n");
                put_stmt(o, in + 1, st, sc, comb);
                break;
            }
            add(o, "elsif %s then\n", cond(st->rhs, sc));
            put_stmt(o, in + 1, st->a, sc, comb);
        }
        pad(o, in);
        add(o, "end if;\n");
        return;
    case S_FOR:
        sc = for_scope(st, sc);
        for (for_set(st->a, sc), n = 0; eval(st->rhs, sc).v; for_set(st->b, sc)) {
            if (++n > MAX_TURNS) {
                unsup(st->line, "a loop that does not end");
            }
            put_stmt(o, in, st->body, sc, comb);
        }
        return;
    case S_CASE:
        size(st->rhs, sc, &w, &s);
        plain = st->rhs->k == E_ID;
        for (arm = st->arms; arm; arm = arm->next) {
            Expr *l;
            for (l = arm->labels; l; l = l->next) {
                int lw, ls;
                size(l, sc, &lw, &ls);
                if (!is_const(l, sc) || lw > w) {
                    plain = 0;
                }
            }
        }
        if (!plain) {
            unsup(st->line, "a case of an expression, or with labels wider than it");
        }
        pad(o, in);
        add(o, "case %s is\n", self(st->rhs, sc));
        for (arm = st->arms; arm; arm = arm->next) {
            Expr *l;
            if (!arm->labels) {
                def = arm;
                continue;
            }
            pad(o, in + 1);
            add(o, "when ");
            for (l = arm->labels; l; l = l->next) {
                add(o, "%s%s", ex(l, sc, w, 0, w), l->next ? " | " : " =>\n");
            }
            put_stmt(o, in + 2, arm->s, sc, comb);
        }
        pad(o, in + 1);
        add(o, "when others =>\n");
        if (def) {
            put_stmt(o, in + 2, def->s, sc, comb);
        } else {
            pad(o, in + 2);
            add(o, "null;\n");
        }
        pad(o, in);
        add(o, "end case;\n");
        return;
    }
}

// the nets a combinational block writes
static void written_by(Stmt *st, Scope *sc, Sym **v, int *n) {
    Stmt *x;
    struct Arm *arm;
    Expr *m, *r;
    Sym *y;
    int i;
    switch (st->k) {
    case S_BLOCK:
        for (x = st->a; x; x = x->next) {
            written_by(x, sc, v, n);
        }
        return;
    case S_IF:
        written_by(st->a, sc, v, n);
        if (st->b) {
            written_by(st->b, sc, v, n);
        }
        return;
    case S_FOR:
        sc = for_scope(st, sc);
        for_set(st->a, sc);
        written_by(st->body, sc, v, n);
        return;
    case S_CASE:
        for (arm = st->arms; arm; arm = arm->next) {
            written_by(arm->s, sc, v, n);
        }
        return;
    case S_ASSIGN:
        y = resolve(st->lhs, sc, &m, &r);
        if (m) {
            unsup(st->line, "a memory written with no clock");
        }
        for (i = 0; i < *n; i++) {
            if (v[i] == y) {
                return;
            }
        }
        if (*n == 64) {
            unsup(st->line, "over 64 nets in a block");
        }
        v[(*n)++] = y;
        return;
    }
}

// 1 when the labels of a case name every value of its w bits
static int names_all(Stmt *st, Scope *sc, int w) {
    struct Arm *arm;
    Expr *l;
    char *seen;
    int n = 0;
    if (w > 16) {
        return 0;
    }
    seen = zalloc((size_t)1 << w);
    for (arm = st->arms; arm; arm = arm->next) {
        for (l = arm->labels; l; l = l->next) {
            u64 v = eval(l, sc).v;
            if (v < (u64)1 << w && !seen[v]) {
                seen[v] = 1;
                n++;
            }
        }
    }
    return n == 1 << w;
}

// marks in set the bits of the net y a statement gives a value on every path
static void given(Stmt *st, Scope *sc, Sym *y, char *set) {
    Stmt *x;
    struct Arm *arm;
    Expr *m, *r;
    char *all, *one;
    int w, s, i, n;
    switch (st->k) {
    case S_BLOCK:
        for (x = st->a; x; x = x->next) {
            given(x, sc, y, set);
        }
        return;
    case S_IF:
        if (is_const(st->rhs, sc)) {
            x = eval(st->rhs, sc).v ? st->a : st->b;
            if (x) {
                given(x, sc, y, set);
            }
            return;
        }
        if (!st->b) {
            return;
        }
        all = zalloc((size_t)y->w);
        one = zalloc((size_t)y->w);
        given(st->a, sc, y, all);
        given(st->b, sc, y, one);
        for (i = 0; i < y->w; i++) {
            set[i] |= all[i] & one[i];
        }
        return;
    case S_FOR:
        sc = for_scope(st, sc);
        for (for_set(st->a, sc), n = 0; eval(st->rhs, sc).v; for_set(st->b, sc)) {
            if (++n > MAX_TURNS) {
                unsup(st->line, "a loop that does not end");
            }
            given(st->body, sc, y, set);
        }
        return;
    case S_CASE:
        size(st->rhs, sc, &w, &s);
        for (arm = st->arms; arm && arm->labels; arm = arm->next)
            ;
        if (!arm && !names_all(st, sc, w)) {
            return; // some value takes none of the arms
        }
        all = zalloc((size_t)y->w);
        memset(all, 1, (size_t)y->w);
        for (arm = st->arms; arm; arm = arm->next) {
            one = zalloc((size_t)y->w);
            given(arm->s, sc, y, one);
            for (i = 0; i < y->w; i++) {
                all[i] &= one[i];
            }
        }
        for (i = 0; i < y->w; i++) {
            set[i] |= all[i];
        }
        return;
    case S_ASSIGN:
        if (resolve(st->lhs, sc, &m, &r) != y) {
            return;
        }
        if (!r) {
            memset(set, 1, (size_t)y->w);
            return;
        }
        if (!is_const(r->b, sc)) {
            return; // one bit, and not known which
        }
        n = sel_width(r, sc);
        i = bit_pos(y, cint(r->k == E_RANGE ? r->c : r->b, sc));
        if (r->k == E_MINUS) {
            i -= n - 1;
        }
        for (; n > 0; n--, i++) {
            if (i >= 0 && i < y->w) {
                set[i] = 1;
            }
        }
        return;
    }
}

static void put_always(Item *i, Scope *sc) {
    Buf b = {0};
    Sym *v[64];
    Stmt *st = i->st;
    int n = 0, k;
    if (i->clk) {
        Sym *c = find(sc, i->clk, i->line);
        if (c->k != Y_NET || c->w != 1) {
            unsup(i->line, "the clock");
        }
        reads(c);
        put_stmt(&b, 3, st, sc, 0);
        if (!b.n) {
            return;
        }
        add(&body,
            "\n  process (%s)\n  begin\n    if rising_edge(%s) then\n%s    end if;\n  end "
            "process;\n\n",
            net_name(c), net_name(c), text_of(&b));
        return;
    }
    while (st->k == S_BLOCK && st->a && !st->a->next) {
        st = st->a;
    }
    if (st->k == S_ASSIGN) { // one assignment: a concurrent one
        if (st->nb) {
            unsup(st->line, "<= in a combinational block");
        }
        put_assign(&body, 1, st->lhs, st->rhs, sc, st->line, 0);
        return;
    }
    written_by(st, sc, v, &n);
    for (k = 0; i->comb && k < n; k++) {
        char *set = zalloc((size_t)v[k]->w);
        given(st, sc, v[k], set);
        if (memchr(set, 0, (size_t)v[k]->w)) {
            unsup(i->line, fmt("an always_comb that can leave %s with no value", v[k]->name));
        }
    }
    for (k = 0; k < n; k++) {
        v[k]->as_var = 1;
    }
    nsens = 0;
    put_stmt(&b, 2, st, sc, 1);
    add(&body, "\n  process (");
    for (k = 0; k < nsens; k++) {
        add(&body, "%s%s", k ? ", " : "", net_name(sens[k]));
    }
    add(&body, ")\n");
    for (k = 0; k < n; k++) {
        add(&body, "    variable %s : %s;\n", net_name(v[k]), type_of(v[k]->w));
    }
    add(&body, "  begin\n");
    // every path writes them (SAPHO has no latch); the variable starts anew
    for (k = 0; k < n; k++) {
        add(&body, "    %s := %s;\n", net_name(v[k]), v[k]->w == 1 ? "'0'" : "(others => '0')");
    }
    add(&body, "%s", text_of(&b));
    for (k = 0; k < n; k++) {
        const char *var = net_name(v[k]);
        v[k]->as_var = 0;
        v[k]->written = 1;
        add(&body, "    %s <= %s;\n", net_name(v[k]), var);
    }
    add(&body, "  end process;\n\n");
}

// ----------------------------------------------------------------------------
// the entities --------------------------------------------------------------------
// ----------------------------------------------------------------------------

typedef struct Todo {
    Item *i;
    Scope *sc;
    struct Todo *next;
} Todo; // what is written once every name is declared

typedef struct Ent {
    const char *key, *name;
    Sym **ports;
    int nports;
    struct Ent *next;
} Ent;
static Ent *ents;
static int nents;
static Buf out; // the entities already written, a child before its parent

static Ent *entity(Module *m, Val *pv, int top);

static Val param_value(Item *p, Val v, Scope *sc);

// the value e gives the parameter p; e is read in the scope at, p's range in sc
static Val param_eval(Item *p, Expr *e, Scope *at, Scope *sc) {
    Val v;
    if (e->k == E_STR) {
        v = (Val){0, 8, 0};
    } else if (p->integer) {
        v = eval_to(e, at, 32);
    } else if (p->m) {
        v = eval_to(e, at, cint(p->m, sc) - cint(p->l, sc) + 1);
    } else {
        v = eval(e, at);
    }
    return param_value(p, v, sc);
}

static Val param_value(Item *p, Val v, Scope *sc) {
    if (p->integer) {
        v.v = extend(v, 32, v.s);
        v.w = 32;
        v.s = 1;
    } else if (p->m) {
        int w = cint(p->m, sc) - cint(p->l, sc) + 1;
        if (w < 1 || w > 64) {
            unsup(p->line, p->name);
        }
        v.v = extend(v, w, v.s);
        v.w = w;
        v.s = p->s;
    } else if (p->s) {
        v.s = 1;
    }
    return v;
}

static Sym *new_net(Scope *sc, Item *i) {
    Sym *y = new_sym(sc, Y_NET, i->name, i->line);
    y->w = 1;
    y->s = i->s;
    y->dir = i->dir;
    y->attr = i->attr;
    if (i->m) {
        int m = cint(i->m, sc), l = cint(i->l, sc);
        y->base = l;
        y->up = m < l;
        y->w = (m < l ? l - m : m - l) + 1;
    }
    if (i->dm) {
        int m = cint(i->dm, sc), l = cint(i->dl, sc);
        y->dbase = m < l ? m : l;
        y->depth = (m < l ? l - m : m - l) + 1;
    }
    y->vn = vhdl_name(fmt("%s%s", sc->prefix, i->name));
    return y;
}

static void collect(Item *i, Scope *sc, Todo ***q);

static void later(Item *i, Scope *sc, Todo ***q) {
    Todo *t = zalloc(sizeof *t);
    t->i = i;
    t->sc = sc;
    **q = t;
    *q = &t->next;
}

static Scope *sub_scope(Scope *sc, const char *name, const char *prefix, int line) {
    Scope *n = zalloc(sizeof *n);
    n->up = sc;
    n->prefix = prefix;
    if (name) {
        new_sym(sc, Y_SCOPE, name, line)->sc = n;
    }
    return n;
}

// 1 when a statement gives the name a value, other than as a for's variable:
// an integer a block computes is a net of 32 bits, not a loop's counter
static int gives(Stmt *st, const char *name) {
    Stmt *x;
    struct Arm *arm;
    switch (st->k) {
    case S_BLOCK:
        for (x = st->a; x; x = x->next) {
            if (gives(x, name)) {
                return 1;
            }
        }
        return 0;
    case S_IF:
        return gives(st->a, name) || (st->b && gives(st->b, name));
    case S_FOR:
        return gives(st->body, name);
    case S_CASE:
        for (arm = st->arms; arm; arm = arm->next) {
            if (gives(arm->s, name)) {
                return 1;
            }
        }
        return 0;
    case S_ASSIGN:
        return st->lhs->k == E_ID && !strcmp(st->lhs->t, name);
    }
    return 0;
}

// Declares the names of a list of items and chooses the generates; the rest
// is left for when every name is known (a scope reads another's nets).
static void collect(Item *i, Scope *sc, Todo ***q) {
    Sym *y;
    Val v;
    int n;
    Item *all = i, *x;
    for (; i; i = i->next) {
        switch (i->k) {
        case I_PARAM:
        case I_LOCAL:
            v = param_eval(i, i->init, sc, sc);
            y = new_sym(sc, Y_CONST, i->name, i->line);
            y->val = v;
            break;
        case I_NET:
            y = new_net(sc, i);
            if (i->init) {
                if (i->reg) {
                    v = eval_to(i->init, sc, y->w);
                    y->init.v = extend(v, y->w, v.s);
                    y->init.w = y->w;
                    y->init.s = y->w > 64 && v.s;
                    y->has_init = 1;
                } else {
                    later(i, sc, q);
                }
            }
            break;
        case I_INTEGER:
        case I_GENVAR:
            for (x = all; x && !(x->k == I_ALWAYS && gives(x->st, i->name)); x = x->next)
                ;
            if (x) {
                y = new_net(sc, i);
                y->w = 32;
                if (i->init) {
                    v = eval(i->init, sc);
                    y->init.v = extend(v, 32, v.s);
                    y->init.w = 32;
                    y->has_init = 1;
                }
                break;
            }
            y = new_sym(sc, Y_VAR, i->name, i->line);
            y->val.w = 32;
            y->val.s = 1;
            break;
        case I_FUNC:
            y = new_sym(sc, Y_FUNC, i->name, i->line);
            y->fn = i;
            break;
        case I_BLOCK:
            collect(i->a,
                    sub_scope(sc, i->name, i->name ? fmt("%s%s_", sc->prefix, i->name) : sc->prefix,
                              i->line),
                    q);
            break;
        case I_IF: {
            Item *b = eval(i->init, sc).v ? i->a : i->b;
            if (b) {
                collect(b->a,
                        sub_scope(sc, b->name,
                                  b->name ? fmt("%s%s_", sc->prefix, b->name) : sc->prefix,
                                  b->line),
                        q);
            }
            break;
        }
        case I_FOR: {
            Scope *lp = loop_scope(i->own, i->name, sc, i->line);
            y = find(lp, i->name, i->line);
            if (y->k != Y_VAR) {
                unsup(i->line, "for");
            }
            v = eval(i->from, lp);
            y->val.v = extend(v, 32, v.s);
            y->bound = 1;
            for (n = 0; eval(i->init, lp).v; n++) {
                const char *b = i->a->name;
                int k = (int)as_signed(y->val.v, 32);
                Scope *in;
                if (n > MAX_TURNS) {
                    unsup(i->line, "a loop that does not end");
                }
                in = sub_scope(sc, b ? fmt("%s[%d]", b, k) : NULL,
                               fmt("%s%s%d_", sc->prefix, b ? fmt("%s_", b) : "g", k), i->line);
                new_sym(in, Y_CONST, i->name, i->line)->val = y->val;
                collect(i->a->a, in, q);
                v = eval(i->step, lp);
                y->val.v = extend(v, 32, v.s);
            }
            y->bound = 0;
            break;
        }
        default:
            later(i, sc, q);
        }
    }
}

// package name; ... endpackage: constants, types and functions
static void p_package(void) {
    Package *k = zalloc(sizeof *k);
    Item *items = NULL, **q = &items;
    Todo *todo = NULL, **tq = &todo;
    need("package");
    k->name = cur_pkg = need_id();
    need(";");
    while (!got("endpackage")) {
        q = p_item(q);
    }
    end_name();
    cur_pkg = NULL;
    k->sc = zalloc(sizeof *k->sc);
    k->sc->prefix = "";
    k->next = packages;
    packages = k;
    collect(items, k->sc, &tq);
    for (; items; items = items->next) {
        if (items->k != I_PARAM && items->k != I_LOCAL && items->k != I_FUNC) {
            unsup(items->line, "what a package has other than constants, types and functions");
        }
    }
}

static Module *find_mod(const char *n, int line) {
    Module *m;
    for (m = mods; m; m = m->next) {
        if (!strcmp(m->name, n)) {
            return m;
        }
    }
    fatal(MSG_VHDL_ERR_NAME, src_name, line, n);
    return NULL;
}

static void put_inst(Item *i, Scope *sc) {
    Module *m = find_mod(i->mod, i->line);
    Item *p;
    Conn *c;
    Ent *e;
    Val *pv;
    Buf map = {0};
    Scope *in = zalloc(sizeof *in); // the child's parameters, for the defaults that use another
    const char *label = vhdl_name(fmt("%s%s", sc->prefix, i->name));
    int n = 0, k;
    in->prefix = "";
    for (p = m->params; p; p = p->next) {
        n++;
    }
    pv = zalloc((size_t)(n + 1) * sizeof *pv);
    for (c = i->par, k = 0, p = m->params; p; p = p->next, k++) {
        Expr *v = NULL;
        Conn *x;
        if (i->par && i->par->name) {
            for (x = i->par; x; x = x->next) {
                if (!strcmp(x->name, p->name)) {
                    v = x->e;
                }
            }
        } else if (c) {
            v = c->e;
            c = c->next;
        }
        pv[k] = v ? param_eval(p, v, sc, in) : param_eval(p, p->init, in, in);
        new_sym(in, Y_CONST, p->name, p->line)->val = pv[k];
    }
    for (c = i->par; c; c = c->next) {
        if (c->name && !find_in(in, c->name)) {
            fatal(MSG_VHDL_ERR_NAME, src_name, c->line, c->name);
        }
    }

    e = entity(m, pv, 0);

    for (c = i->port; c; c = c->next) {
        if (c->name) {
            for (k = 0; k < e->nports && strcmp(e->ports[k]->name, c->name); k++)
                ;
            if (k == e->nports) {
                fatal(MSG_VHDL_ERR_NAME, src_name, c->line, c->name);
            }
        }
    }
    for (c = i->port, k = 0; k < e->nports; k++) {
        Sym *q = e->ports[k], *y;
        Expr *x = NULL, *mm, *r;
        const char *act;
        int w, s;
        if (i->port && i->port->name) {
            Conn *z;
            for (z = i->port; z; z = z->next) {
                if (!strcmp(z->name, q->name)) {
                    x = z->e;
                }
            }
        } else if (c) {
            x = c->e;
            c = c->next;
        }
        if (q->dir == 1) {
            y = x && x->k == E_ID ? resolve(x, sc, &mm, &r) : NULL;
            if (y && y->k == Y_NET && !y->depth && y->w == q->w) {
                reads(y);
                act = net_name(y);
            } else { // an expression gets a signal of its own
                act = helper(fmt("%s_%s", label, q->name), q->w);
                add(&body, "  %s <= %s;\n", act,
                    x           ? assigned(x, sc, q->w)
                    : q->w == 1 ? "'0'"
                                : "(others => '0')");
            }
        } else if (!x) {
            act = "open";
        } else {
            const char *t = target(x, sc, &w);
            if (w == q->w) {
                act = t;
            } else {
                act = helper(fmt("%s_%s", label, q->name), q->w);
                add(&body, "  %s <= %s;\n", t, fit(act, q->w, w, q->s));
            }
            (void)s;
        }
        add(&map, "%s      %s => %s", k ? ",\n" : "", q->vn, act);
    }
    add(&body, "\n  %s : entity work.%s\n    port map (\n%s\n    );\n\n", label, e->name,
        text_of(&map));
}

// the attributes of a module or a net that a VHDL tool also reads: name = "text"
static void put_attr(Buf *o, const char *attr, const char *of, const char *what, Buf *seen) {
    const char *p = attr;
    while (p && *p) {
        char *n;
        const char *a;
        Buf v = {0};
        while (isspace((unsigned char)*p) || *p == ',') {
            p++;
        }
        if (!*p) {
            return;
        }
        for (a = p; id_char((unsigned char)*p); p++)
            ;
        n = fmt("%.*s", (int)(p - a), a);
        while (isspace((unsigned char)*p)) {
            p++;
        }
        if (*p != '=') {
            unsup(0, attr);
        }
        for (p++; isspace((unsigned char)*p); p++)
            ;
        if (*p != '"') {
            unsup(0, attr);
        }
        for (p++; *p && *p != '"'; p++) {
            if (*p == '\\' && p[1]) {
                p++;
            }
            add(&v, *p == '"' ? "\"\"" : "%c", *p); // a quote inside a VHDL text is written twice
        }
        if (*p) {
            p++;
        }
        if (!strstr(text_of(seen), fmt("|%s|", n))) {
            add(o, "  attribute %s : string;\n", n);
            add(seen, "|%s|", n);
        }
        add(o, "  attribute %s of %s : %s is \"%s\";\n", n, of, what, text_of(&v));
    }
}

static void put_decl(Buf *o, Sym *y, Buf *seen) {
    const char *n = net_name(y);
    int i, k;
    if (!y->depth) {
        add(o, "  signal %s : %s", n, type_of(y->w));
        if (y->has_init) {
            if (y->w > 1 && !y->init.v) {
                add(o, " := (others => '0')");
            } else {
                add(o, " := %s", lit(y->init.v, y->w, y->init.s));
            }
        }
        add(o, ";\n");
    } else {
        add(o, "  type %s_t is array (0 to %d) of %s;\n  signal %s : %s_t", n, y->depth - 1,
            type_of(y->w), n, n);
        if (y->minit) {
            int per = y->w > 24 ? 4 : 6;
            add(o, " := (");
            for (i = k = 0; i < y->depth; i++) {
                if (y->mset[i]) {
                    add(o, "%s%d => %s,", k++ % per ? " " : "\n    ", i,
                        lit(y->minit[i].v, y->w, y->minit[i].s));
                }
            }
            if (k == y->depth) {
                o->n--; // every word has its value: no others
            } else {
                add(o, "\n    others => %s", y->w == 1 ? "'0'" : "(others => '0')");
            }
            add(o, ")");
        }
        add(o, ";\n");
    }
    if (y->attr) {
        put_attr(o, y->attr, n, "signal", seen);
    }
}

static void put_nets(Buf *o, Scope *sc, Buf *seen) {
    Sym *y;
    for (y = sc->syms; y; y = y->next) {
        if (y->k == Y_SCOPE) {
            put_nets(o, y->sc, seen);
        }
        if (y->k == Y_NET && (!y->dir || y->outer) && (y->read || y->written)) {
            put_decl(o, y, seen);
        }
    }
}

// the scopes with no name are in no table: every scope of the entity, in order
static Scope **scopes;
static int nscopes;

static void put_all_nets(Buf *o, Todo *t, Scope *sc, Buf *seen) {
    int i;
    nscopes = 0;
    put_nets(o, sc, seen);
    for (; t; t = t->next) {
        Scope *s;
        for (s = t->sc; s; s = s->up) {
            Sym *y;
            int known = s == sc;
            if (!known) {
                for (y = s->up->syms; y; y = y->next) {
                    if (y->k == Y_SCOPE && y->sc == s) {
                        known = 1;
                    }
                }
            }
            for (i = 0; !known && i < nscopes; i++) {
                if (scopes[i] == s) {
                    known = 1;
                }
            }
            if (known) {
                continue;
            }
            scopes = realloc(scopes, (size_t)(nscopes + 1) * sizeof *scopes);
            if (!scopes) {
                fprintf(stderr, "vhdlcomp: out of memory\n");
                exit(EXIT_FAILURE);
            }
            scopes[nscopes++] = s;
            put_nets(o, s, seen);
        }
    }
}

// module m with the parameters pv: its entity, written if it is not yet
static Ent *entity(Module *m, Val *pv, int top) {
    Buf key = {0}, notes = {0}, o = {0}, seen = {0}, keep_decl = decl, keep_body = body;
    char **keep_used = used;
    int keep_nused = nused, i, n = 0, np = 0;
    Scope *sc = zalloc(sizeof *sc);
    Todo *todo = NULL, **q = &todo, *t;
    Item *p;
    Ent *e, **eq;
    Sym *y;

    add(&key, "%s", m->name);
    for (i = 0, p = m->params; p; p = p->next, i++) {
        add(&key, " %s=%llu/%d/%d", p->name, (unsigned long long)pv[i].v, pv[i].w, pv[i].s);
        if (p->init->k != E_STR) {
            if (n++ % 6 == 0) {
                add(&notes, "\n--  ");
            }
            add(&notes, " %s=%lld", p->name,
                pv[i].s ? (long long)as_signed(pv[i].v, pv[i].w) : (long long)pv[i].v);
        }
    }
    for (e = ents; e; e = e->next) {
        if (!strcmp(e->key, key.s)) {
            return e;
        }
    }

    e = zalloc(sizeof *e);
    e->key = key.s;
    e->name = m->nent++ ? fmt("%s_v%d", m->name, m->nent) : m->name;
    nents++;

    memset(&decl, 0, sizeof decl);
    memset(&body, 0, sizeof body);
    used = NULL;
    nused = 0;
    sc->prefix = "";
    for (i = 0, p = m->params; p; p = p->next, i++) {
        new_sym(sc, Y_CONST, p->name, p->line)->val = pv[i];
    }
    for (p = m->ports; p; p = p->next) {
        np++;
    }
    e->ports = zalloc((size_t)(np + 1) * sizeof *e->ports);
    for (p = m->ports; p; p = p->next) {
        y = new_net(sc, p);
        e->ports[e->nports++] = y;
        if (y->depth) {
            unsup(p->line, "a memory at a port");
        }
        if (p->init) {
            Val v = eval_to(p->init, sc, y->w);
            y->init.v = extend(v, y->w, v.s);
            y->init.s = y->w > 64 && v.s;
            y->has_init = 1;
        }
        // An output has a signal behind it, which can be read and can have a
        // first value; and so has a vector pin of the top, whose type at the
        // pin is not the one inside.
        y->outer = y->dir == 2 || (top && y->w > 1);
        if (y->outer) {
            vhdl_name(fmt("%s_i", y->vn));
            y->written = 1;
        }
    }
    collect(m->items, sc, &q);

    for (t = todo; t; t = t->next) {
        if (t->i->k == I_INITIAL) {
            run(t->i->st, t->sc);
        }
    }
    for (t = todo; t; t = t->next) {
        switch (t->i->k) {
        case I_NET: { // wire x = e;
            Expr id = {0};
            id.k = E_ID;
            id.line = t->i->line;
            id.t = t->i->name;
            put_assign(&body, 1, &id, t->i->init, t->sc, t->i->line, 0);
            break;
        }
        case I_ASSIGN:
            put_assign(&body, 1, t->i->lhs, t->i->init, t->sc, t->i->line, 0);
            break;
        case I_ALWAYS:
            put_always(t->i, t->sc);
            break;
        case I_INST:
            put_inst(t->i, t->sc);
            break;
        }
    }

    add(&o, "-- ----------------------------------------------------------------------------\n");
    add(&o, "-- %s%s%s\n", e->name, notes.n ? ", with" : "", text_of(&notes));
    add(&o, "-- ----------------------------------------------------------------------------\n\n");
    add(&o,
        "library ieee;\nuse ieee.std_logic_1164.all;\nuse ieee.numeric_std.all;\nuse "
        "work.%s_pkg.all;\n\n",
        mods->name);
    add(&o, "entity %s is\n  port (\n", e->name);
    for (i = 0; i < e->nports; i++) {
        y = e->ports[i];
        add(&o, "    %s : %s %s%s\n", y->vn, y->dir == 1 ? "in " : "out",
            top && y->w > 1 ? fmt("std_logic_vector(%d downto 0)", y->w - 1) : type_of(y->w),
            i + 1 < e->nports ? ";" : "");
    }
    add(&o, "  );\nend entity;\n\narchitecture rtl of %s is\n", e->name);
    if (m->attr) {
        put_attr(&o, m->attr, "rtl", "architecture", &seen);
    }
    put_all_nets(&o, todo, sc, &seen);
    add(&o, "%sbegin\n\n", text_of(&decl));
    for (i = 0; i < e->nports; i++) {
        y = e->ports[i];
        if (!y->outer) {
            continue;
        }
        if (y->dir == 1) {
            add(&o, "  %s_i <= unsigned(%s);\n", y->vn, y->vn);
        } else {
            add(&o, top && y->w > 1 ? "  %s <= std_logic_vector(%s_i);\n" : "  %s <= %s_i;\n",
                y->vn, y->vn);
        }
    }
    add(&o, "\n%s\nend architecture;\n\n", text_of(&body));
    add(&out, "%s", o.s);

    for (eq = &ents; *eq; eq = &(*eq)->next)
        ;
    *eq = e;
    decl = keep_decl;
    body = keep_body;
    used = keep_used;
    nused = keep_nused;
    return e;
}

// ----------------------------------------------------------------------------
// the package of the functions the expressions use -----------------------------------
// ----------------------------------------------------------------------------

static const char *const pkg_decl =
    "  function b2s(c : boolean) return std_logic;                                 -- '1' when c "
    "is true\n"
    "  function b2i(x : std_logic) return natural;                                 -- a bit as an "
    "index\n"
    "  function lsb(x : unsigned) return std_logic;                                -- the last "
    "bit\n"
    "  function any(x : unsigned) return std_logic;                                -- the or of "
    "the bits\n"
    "  function every(x : unsigned) return std_logic;                              -- the and of "
    "the bits\n"
    "  function parity(x : unsigned) return std_logic;                             -- the xor of "
    "the bits\n"
    "  function zx(x : std_logic; n : positive) return unsigned;                   -- n bits, "
    "zeros at the left\n"
    "  function zx(x : unsigned; n : positive) return unsigned;\n"
    "  function sx(x : std_logic; n : positive) return unsigned;                   -- n bits, the "
    "sign at the left\n"
    "  function sx(x : unsigned; n : positive) return unsigned;\n"
    "  function sel(c : boolean; a, b : std_logic) return std_logic;               -- a when c is "
    "true, else b\n"
    "  function sel(c : boolean; a, b : unsigned) return unsigned;\n"
    "  function rep(x : std_logic; n : positive) return unsigned;                  -- x repeated n "
    "times\n"
    "  function rep(x : unsigned; n : positive) return unsigned;\n"
    "  function shl(x : unsigned; k : unsigned) return unsigned;                   -- x shifted by "
    "k: left,\n"
    "  function shl(x : unsigned; k : std_logic) return unsigned;\n"
    "  function shr(x : unsigned; k : unsigned) return unsigned;                   -- right with "
    "zeros,\n"
    "  function shr(x : unsigned; k : std_logic) return unsigned;\n"
    "  function sar(x : unsigned; k : unsigned) return unsigned;                   -- right with "
    "the sign\n"
    "  function sar(x : unsigned; k : std_logic) return unsigned;\n"
    "  function bit_at(x : unsigned; k : unsigned) return std_logic;               -- bit k, 0 "
    "past the end\n"
    "  function bit_at(x : unsigned; k : std_logic) return std_logic;\n"
    "  function bit_at(x : std_logic; k : unsigned) return std_logic;\n"
    "  function bit_at(x : std_logic; k : std_logic) return std_logic;\n"
    "  function word(x : unsigned; n : positive) return unsigned;                  -- the address "
    "x of a memory of n words\n"
    "  function inside(x : unsigned; n : positive) return boolean;                 -- false, in a "
    "simulation, past its end\n";

// (a variable gets its first value in the body: Quartus makes latches of one
// that has it in its declaration and is then changed under an if)
static const char *const pkg_body =
    "  function b2s(c : boolean) return std_logic is\n"
    "  begin\n    if c then return '1'; else return '0'; end if;\n  end function;\n\n"
    "  function b2i(x : std_logic) return natural is\n"
    "  begin\n    if x = '1' then return 1; else return 0; end if;\n  end function;\n\n"
    "  function lsb(x : unsigned) return std_logic is\n"
    "    alias v : unsigned(x'length - 1 downto 0) is x;\n"
    "  begin\n    return v(0);\n  end function;\n\n"
    "  function any(x : unsigned) return std_logic is\n"
    "    variable r : std_logic;\n"
    "  begin\n    r := '0'; for i in x'range loop r := r or x(i); end loop;\n    return r;\n  end "
    "function;\n\n"
    "  function every(x : unsigned) return std_logic is\n"
    "    variable r : std_logic;\n"
    "  begin\n    r := '1'; for i in x'range loop r := r and x(i); end loop;\n    return r;\n  end "
    "function;\n\n"
    "  function parity(x : unsigned) return std_logic is\n"
    "    variable r : std_logic;\n"
    "  begin\n    r := '0'; for i in x'range loop r := r xor x(i); end loop;\n    return r;\n  end "
    "function;\n\n"
    "  function zx(x : std_logic; n : positive) return unsigned is\n"
    "    variable r : unsigned(n - 1 downto 0);\n"
    "  begin\n    r := (others => '0'); r(0) := x;\n    return r;\n  end function;\n\n"
    "  function zx(x : unsigned; n : positive) return unsigned is\n"
    "  begin\n    return resize(x, n);\n  end function;\n\n"
    "  function sx(x : std_logic; n : positive) return unsigned is\n"
    "    variable r : unsigned(n - 1 downto 0);\n"
    "  begin\n    r := (others => x); return r;\n  end function;\n\n"
    "  function sx(x : unsigned; n : positive) return unsigned is\n"
    "  begin\n    return unsigned(resize(signed(x), n));\n  end function;\n\n"
    "  function sel(c : boolean; a, b : std_logic) return std_logic is\n"
    "  begin\n    if c then return a; else return b; end if;\n  end function;\n\n"
    "  function sel(c : boolean; a, b : unsigned) return unsigned is\n"
    "    variable r : unsigned(a'length - 1 downto 0);\n"
    "  begin\n    if c then r := a; else r := b; end if;\n    return r;\n  end function;\n\n"
    "  function rep(x : std_logic; n : positive) return unsigned is\n"
    "    variable r : unsigned(n - 1 downto 0);\n"
    "  begin\n    r := (others => x); return r;\n  end function;\n\n"
    "  function rep(x : unsigned; n : positive) return unsigned is\n"
    "    variable r : unsigned(n * x'length - 1 downto 0);\n"
    "  begin\n    for i in 0 to n - 1 loop r((i + 1) * x'length - 1 downto i * x'length) := x; end "
    "loop;\n    return r;\n  end function;\n\n"
    "  -- a shift by 2**i a bit of k; past the width, everything has left\n"
    "  function amount(i, w : natural) return natural is\n"
    "  begin\n    if i > 15 then return w; elsif 2 ** i > w then return w; else return 2 ** i; end "
    "if;\n  end function;\n\n"
    "  function shl(x : unsigned; k : unsigned) return unsigned is\n"
    "    alias a : unsigned(k'length - 1 downto 0) is k;\n"
    "    variable r : unsigned(x'length - 1 downto 0);\n"
    "  begin\n    r := x; for i in 0 to a'high loop if a(i) = '1' then r := shift_left(r, "
    "amount(i, x'length)); end if; end loop;\n    return r;\n  end function;\n\n"
    "  function shl(x : unsigned; k : std_logic) return unsigned is\n"
    "  begin\n    if k = '1' then return shift_left(x, 1); else return x; end if;\n  end "
    "function;\n\n"
    "  function shr(x : unsigned; k : unsigned) return unsigned is\n"
    "    alias a : unsigned(k'length - 1 downto 0) is k;\n"
    "    variable r : unsigned(x'length - 1 downto 0);\n"
    "  begin\n    r := x; for i in 0 to a'high loop if a(i) = '1' then r := shift_right(r, "
    "amount(i, x'length)); end if; end loop;\n    return r;\n  end function;\n\n"
    "  function shr(x : unsigned; k : std_logic) return unsigned is\n"
    "  begin\n    if k = '1' then return shift_right(x, 1); else return x; end if;\n  end "
    "function;\n\n"
    "  function sar(x : unsigned; k : unsigned) return unsigned is\n"
    "    alias a : unsigned(k'length - 1 downto 0) is k;\n"
    "    variable r : signed(x'length - 1 downto 0);\n"
    "  begin\n    r := signed(x); for i in 0 to a'high loop if a(i) = '1' then r := shift_right(r, "
    "amount(i, x'length)); end if; end loop;\n    return unsigned(r);\n  end function;\n\n"
    "  function sar(x : unsigned; k : std_logic) return unsigned is\n"
    "  begin\n    if k = '1' then return unsigned(shift_right(signed(x), 1)); else return x; end "
    "if;\n  end function;\n\n"
    "  function bit_at(x : unsigned; k : unsigned) return std_logic is\n"
    "    alias v : unsigned(x'length - 1 downto 0) is x;\n"
    "    variable r : std_logic;\n"
    "  begin\n    r := '0'; for i in v'range loop if k = i then r := v(i); end if; end loop;\n    "
    "return r;\n  end function;\n\n"
    "  function bit_at(x : unsigned; k : std_logic) return std_logic is\n"
    "    alias v : unsigned(x'length - 1 downto 0) is x;\n"
    "  begin\n    if k = '0' then return v(0); elsif x'length > 1 then return v(v'high - (x'length "
    "- 2)); else return '0'; end if;\n  end function;\n\n"
    "  function bit_at(x : std_logic; k : unsigned) return std_logic is\n"
    "  begin\n    if k = 0 then return x; else return '0'; end if;\n  end function;\n\n"
    "  function bit_at(x : std_logic; k : std_logic) return std_logic is\n"
    "  begin\n    if k = '0' then return x; else return '0'; end if;\n  end function;\n\n"
    "  -- past the end Verilog reads x and drops a write, and VHDL stops: a\n"
    "  -- simulation reads word 0 there. A synthesis does not see the test\n"
    "  function word(x : unsigned; n : positive) return unsigned is\n"
    "  begin\n    -- synthesis translate_off\n    if x >= n then return to_unsigned(0, x'length); "
    "end if;\n    -- synthesis translate_on\n    return x;\n  end function;\n\n"
    "  function inside(x : unsigned; n : positive) return boolean is\n"
    "  begin\n    -- synthesis translate_off\n    if x >= n then return false; end if;\n    -- "
    "synthesis translate_on\n    return true;\n  end function;\n\n";

int main(int argc, char **argv) {
    const char *in = NULL, *attr = NULL, *sarif = NULL;
    char *path, *text, *p;
    FILE *f;
    Module *m;
    Item *i;
    Val *pv;
    Scope *sc = zalloc(sizeof *sc);
    long n;
    int k, nm = 0;

    console_utf8();
    lang_en = yanc_lang(&argc, argv, "vhdlcomp");
    for (k = 1; k < argc; k++) {
        if (!strcmp(argv[k], "-h") || !strcmp(argv[k], "--help")) {
            printf(MSG_VHDL_HELP, YANC_VERSION);
            return 0;
        } else if (!strcmp(argv[k], "-V") || !strcmp(argv[k], "--version")) {
            printf("vhdlcomp %s\n", YANC_VERSION);
            return 0;
        } else if (!strcmp(argv[k], "--sarif") && k + 1 < argc) {
            sarif = argv[++k];
        } else if (argv[k][0] != '-' && !in) {
            in = argv[k];
        } else {
            fatal(MSG_VHDL_ERR_OPTION, argv[k]);
        }
    }
    if (!in) {
        fprintf(stderr, MSG_VHDL_HELP, YANC_VERSION);
        return 1;
    }
    if (sarif) {
        sarif_open(sarif, in, "vhdlcomp", YANC_VERSION);
    }
    n = (long)strlen(in);
    if (n > 2 && !strcmp(in + n - 2, ".v")) {
        path = fmt("%.*s.vhd", (int)n - 2, in);
    } else if (n > 3 && !strcmp(in + n - 3, ".sv")) {
        path = fmt("%.*s.vhd", (int)n - 3, in);
    } else {
        fatal(MSG_VHDL_ERR_EXT, in);
        return 1;
    }

    f = fopen(in, "rb");
    if (!f) {
        fatal(MSG_VHDL_ERR_OPEN, in);
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    text = zalloc((size_t)n + 1);
    if (fread(text, 1, (size_t)n, f) != (size_t)n) {
        fatal(MSG_VHDL_ERR_OPEN, in);
    }
    fclose(f);
    for (src_name = in, p = (char *)in; *p; p++) {
        if (*p == '/' || *p == '\\') {
            src_name = p + 1;
        }
    }
    src_path = in;

    lex(text);
    while (tok[tp].k != T_END) {
        if (is("package")) {
            p_package();
            continue;
        }
        attr = NULL;
        if (tok[tp].k == T_ATTR) {
            attr = tok[tp++].t;
        }
        p_module(attr);
        nm++;
    }
    if (!mods) {
        fatal(MSG_VHDL_ERR_SYNTAX, src_name, 1, "module", tok[tp].t);
    }

    // the top is the first module, with its parameters' own values
    m = mods;
    sc->prefix = "";
    for (k = 0, i = m->params; i; i = i->next) {
        k++;
    }
    pv = zalloc((size_t)(k + 1) * sizeof *pv);
    for (k = 0, i = m->params; i; i = i->next, k++) {
        pv[k] = param_eval(i, i->init, sc, sc);
        new_sym(sc, Y_CONST, i->name, i->line)->val = pv[k];
    }
    entity(m, pv, 1);

    f = fopen(path, "wb");
    if (!f) {
        fatal(MSG_VHDL_ERR_OPEN, path);
    }
    fprintf(f, "-- %s.vhd -- the circuit of %s in VHDL, written by vhdlcomp %s.\n", m->name,
            src_name, YANC_VERSION);
    fprintf(f, "-- It is VHDL-93, uses only ieee.std_logic_1164 and ieee.numeric_std, and needs\n");
    fprintf(f,
            "-- no other file; the top is the last entity. The generates and the parameters of\n");
    fprintf(f, "-- the Verilog are resolved: an entity is a module with the values its comment\n");
    fprintf(f, "-- names. The comments that explain the circuit are in %s.\n", src_name);
    fprintf(f, "-- Not to be edited: run yanc again.\n\n");
    fprintf(f,
            "library ieee;\nuse ieee.std_logic_1164.all;\nuse ieee.numeric_std.all;\n\npackage "
            "%s_pkg is\n%send package;\n\n",
            m->name, pkg_decl);
    fprintf(f, "package body %s_pkg is\n\n%send package body;\n\n%s", m->name, pkg_body, out.s);
    if (fclose(f)) {
        fatal(MSG_VHDL_ERR_OPEN, path);
    }
    printf(MSG_VHDL_DONE, path, m->name, nents, nm);
    sarif_done();
    return 0;
}
