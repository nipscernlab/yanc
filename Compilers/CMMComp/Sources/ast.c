// ----------------------------------------------------------------------------
// AST nodes for statements (see ast.h for the design notes) ------------------
// ----------------------------------------------------------------------------

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "../Headers/ast.h"
#include "../Headers/global.h"
#include "../Headers/symbols.h"    // v_table[].name for the dump
#include "../Headers/directives.h" // nbmant / nbexpo / nubits for the constant ranges
#include "../Headers/messages.h"

// needed by the expression-tree walker (ast_emit_expr) below
#include "../Headers/oper.h"
#include "../Headers/stdlib.h"
#include "../Headers/array_index.h"
#include "../Headers/data_use.h"
#include "../Headers/functions.h"

// needed by the stmt_node walker
#include "../Headers/data_assign.h"
#include "../Headers/data_declar.h" // declare_arr_*_emit for STMT_DECLAR_* walker
#include "../Headers/interrupt.h"
#include "../Headers/diag.h"
#include "../Headers/arrlife.h"
#include "../Headers/convert.h" // get_cmp_cst for complex cond loads
#include "../Headers/dirac.h"   // the Dirac notation in loops
#include "../../common/xstr.h"

static void expr_free(expr_node *n); // frees the node and every descendant recursively

// ----------------------------------------------------------------------------
// expressions ----------------------------------------------------------------
// ----------------------------------------------------------------------------

expr expr_make(int type, int id) {
    expr e = {type, id};
    return e;
}

// ----------------------------------------------------------------------------
// expression AST constructors / destructor -----------------------------------
// ----------------------------------------------------------------------------
// Every `exp` reduction in CMMComp.y calls one of these to build the subtree
// it just parsed. Codegen happens later in the walker.

static expr_node *enode_new(expr_kind k) {
    expr_node *n = xcalloc(1, sizeof(*n));
    n->kind = k;
    n->line = pctx.line_num + 1;
    return n;
}

expr_node *expr_lit(int type, int id) {
    expr_node *n = enode_new(EXPR_LITERAL);
    n->type = type;
    n->id = id;
    return n;
}

expr_node *expr_var(int type, int id) {
    expr_node *n = enode_new(EXPR_VAR);
    n->type = type;
    n->id = id;
    return n;
}

// type is intentionally not a parameter: composite nodes carry n->type = TY_NONE
// out of enode_new (calloc), and typecheck_expr fills it bottom-up before
// codegen runs.
expr_node *expr_binop(int op, expr_node *left, expr_node *right) {
    expr_node *n = enode_new(EXPR_BINOP);
    n->op = op;
    n->left = left;
    n->right = right;
    return n;
}

// the text of a real literal, or of its negation, as the source wrote it,
// with the sign `pre` in front ("" or "-"); NULL when n is not one. The block
// is the caller's
static char *real_lit_text(const expr_node *n, const char *pre) {
    int neg = 0;
    if (n->kind == EXPR_UNOP && n->op == OP_NEG && n->left) {
        neg = 1;
        n = n->left;
    }
    if (n->kind != EXPR_LITERAL || (n->type != TY_INT && n->type != TY_FLOAT)) {
        return NULL;
    }
    return xasprintf("%s%s%s", pre, neg ? "-" : "", v_table[n->id].name);
}

static int imag_lit(const expr_node *n) {
    return n->kind == EXPR_LITERAL && n->type == TY_CCONST && cnum_is_imag(n->id);
}

// a + b and a - b as the program writes them: a real literal and an
// imaginary one (3 + 2i, -1.5 - 0.5i, 2i + 3) are one comp literal, as the
// lexer gave them before; a real expression and an imaginary literal
// (y*3 + 2i) are complex(y*3, 2), with no add of the zero real part; anything
// else is the operation. No arithmetic is done here: an imaginary literal's
// real part is zero, so the parts are only put side by side
static int is_real_exp(expr_node *n) {
    typecheck_expr(n);
    return n->type == TY_INT || n->type == TY_FLOAT;
}

expr_node *expr_addsub(int op, expr_node *left, expr_node *right) {
    if (op != OP_ADD && op != OP_SUB) {
        return expr_binop(op, left, right);
    }
    char *re;
    int id = -1;
    if (imag_lit(right) && (re = real_lit_text(left, ""))) {
        id = cnum_join(re, op == OP_SUB, right->id);
        free(re);
    } else if (imag_lit(left) && (re = real_lit_text(right, op == OP_SUB ? "-" : ""))) {
        if (op == OP_SUB && re[1] == '-') {
            memmove(re, re + 2, strlen(re + 2) + 1); // 2i - -3: the real part is 3
        }
        id = cnum_join(re, 0, left->id); // 2i - 3: the real part is -3
        free(re);
    }
    if (id >= 0) {
        expr_free(left);
        expr_free(right);
        return expr_lit(TY_CCONST, id);
    }

    if (imag_lit(right) && is_real_exp(left)) { // x + bi, x - bi
        expr_node *im = expr_lit(TY_FLOAT, cnum_imag_fnum(right->id, op == OP_SUB));
        expr_free(right);
        return expr_stdlib(OP_STD_COMP, 0, left, im);
    }
    if (imag_lit(left) && is_real_exp(right)) { // bi + x, bi - x
        expr_node *im = expr_lit(TY_FLOAT, cnum_imag_fnum(left->id, 0));
        expr_free(left);
        return expr_stdlib(OP_STD_COMP, 0, op == OP_SUB ? expr_unop(OP_NEG, right) : right, im);
    }
    return expr_binop(op, left, right);
}

// -e as the program writes it: the negation of an imaginary literal is one
expr_node *expr_minus(expr_node *e) {
    if (imag_lit(e)) {
        int id = cnum_join("0", 1, e->id);
        expr_free(e);
        return expr_lit(TY_CCONST, id);
    }
    return expr_unop(OP_NEG, e);
}

expr_node *expr_unop(int op, expr_node *operand) {
    expr_node *n = enode_new(EXPR_UNOP);
    n->op = op;
    n->left = operand;
    return n;
}

expr_node *expr_array_index(int type, int id, int reversed, expr_node *idx, expr_node *idx2) {
    expr_node *n = enode_new(EXPR_ARRAY_INDEX);
    n->type = type;
    n->id = id;       // array variable index
    n->op = reversed; // 0=x[i], 1=x[i)
    n->left = idx;
    n->right = idx2; // NULL for 1D
    return n;
}

// a const array is never written (#234): every statement and expression that
// writes an element, or a whole array, passes its name through here
static void const_write_check(int id) {
    if (id >= 0 && v_table[id].qual == SQ_CONST) {
        fatal(MSG_ERR_CONST_WRITE, pctx.line_num + 1, strip_fn_prefix(v_table[id].name));
    }
}

expr_node *expr_pplus(int type, int id, expr_node *idx, expr_node *idx2, int step) {
    const_write_check(id);
    expr_node *n = enode_new(EXPR_PPLUS);
    n->type = type;
    n->op = step;    // STEP_DEC for --, STEP_PRE for the prefix form
    n->id = id;      // variable being incremented or decremented
    n->left = idx;   // NULL for scalar id++
    n->right = idx2; // NULL unless 2D
    return n;
}

expr_node *expr_stdlib(int op, int port, expr_node *a, expr_node *b) {
    expr_node *n = enode_new(EXPR_STDLIB_CALL);
    n->op = op;
    n->id = port; // INUM port for IN/FIN/OUT, 0 for compute-only calls
    n->left = a;
    n->right = b;
    return n;
}

expr_node *expr_func_call(int type, int id, expr_node **args, int n_args) {
    expr_node *n = enode_new(EXPR_FUNC_CALL);
    n->type = type;
    n->id = id;     // function's v_table index
    n->args = args; // takes ownership
    n->n_args = n_args;
    return n;
}

// Dirac chains. While the parser reads a chain, it is a left-nested product
// of EXPR_DIRAC_REF leaves whose roles are still unknown (op = 0); the first
// leaf keeps op = -1 when the chain was opened by ⟨. dirac_close gives every
// leaf its role once the closing token is known.
static expr_node *dirac_ref(int id) {
    expr_node *n = enode_new(EXPR_DIRAC_REF);
    n->type = v_table[id].type;
    n->id = id;
    return n;
}

expr_node *dirac_open(int opened_by_bra, int id) {
    expr_node *n = dirac_ref(id);
    n->op = opened_by_bra ? -1 : 0;
    return n;
}

expr_node *dirac_push(expr_node *chain, int id) {
    return expr_dirac_prod(chain, dirac_ref(id));
}

// the leaves of a chain in source order
static int dirac_leaves(expr_node *n, expr_node **out, int k) {
    if (n->kind == EXPR_DIRAC_PROD) {
        k = dirac_leaves(n->left, out, k);
        return dirac_leaves(n->right, out, k);
    }
    if (k < 256) {
        out[k] = n;
    }
    return k + 1;
}

expr_node *dirac_close(expr_node *chain, int closed_by_ket) {
    expr_node *leaf[256];
    int k = dirac_leaves(chain, leaf, 0);
    if (k > 256) {
        fatal(MSG_ERR_SYNTAX, chain->line);
    }
    int opened_by_bra = (leaf[0]->op == -1);

    // ⟨a⟩ has no bar: neither an inner product nor a vector
    if (k == 1 && opened_by_bra && closed_by_ket) {
        fatal(MSG_ERR_SYNTAX, chain->line);
    }

    for (int j = 0; j < k; j++) {
        if (j == 0 && opened_by_bra) {
            leaf[j]->op = DIRAC_ROLE_BRA;
        } else if (j == k - 1 && closed_by_ket) {
            leaf[j]->op = DIRAC_ROLE_KET;
        } else {
            leaf[j]->op = DIRAC_ROLE_MAT;
        }
    }
    return chain;
}

expr_node *expr_dirac_prod(expr_node *left, expr_node *right) {
    expr_node *n = enode_new(EXPR_DIRAC_PROD);
    n->left = left;
    n->right = right;
    return n;
}

expr_node *expr_dirac_const(int which) {
    expr_node *n = enode_new(EXPR_DIRAC_CONST);
    n->op = which;
    return n;
}

expr_node *expr_dirac_in(int port) {
    expr_node *n = enode_new(EXPR_DIRAC_IN);
    n->id = port;
    return n;
}

void dirac_not_vector(int id) {
    char *name = strip_fn_prefix(v_table[id].name);
    if (v_table[id].type == TY_NONE) {
        fatal(MSG_ERR_DECL_FIRST, pctx.line_num + 1, name);
    } else {
        fatal(MSG_ERR_NOT_A_VECTOR, pctx.line_num + 1, name);
    }
}

static void expr_free(expr_node *n) {
    if (!n) {
        return;
    }
    expr_free(n->left);
    expr_free(n->right);
    for (int i = 0; i < n->n_args; i++) {
        expr_free(n->args[i]);
    }
    free(n->args);
    free(n);
}

// ----------------------------------------------------------------------------
// expression tree walker (codegen) -------------------------------------------
// ----------------------------------------------------------------------------
// Single entry point for expression codegen. Dispatches on n->kind, recurses
// into children, and calls the oper_*/builtin_*/arr_*/pplus_*/num2exp/
// id2exp/par_check helpers in left-to-right post-order, the order the parser
// reduces, except where reordering saves instructions (see the binop case).
//
// Result POD carries the freshly-emitted value's location: id == 0 means
// "in the accumulator", id > 0 means "in v_table[id].name".

static expr ast_emit_expr_impl(expr_node *n);

// True iff n is an EXPR_LITERAL whose numeric value equals `want` (e.g. 0 or
// 1). Used by the algebraic-identity folder in ast_emit_expr_impl. The
// literal text is whatever the lexer matched ("0", "0.0", "1", "1.0", ...);
// atof() gives an exact result for these inputs, so == comparison is safe.
// is statement s nothing but a jump (break / continue / a switch's break, alone
// or alone in a block)? Then write its target label into buf.
static int jump_only_target(stmt_node *s, char *buf, size_t sz) {
    while (s && s->kind == STMT_BLOCK && s->kids_n == 1) {
        s = s->kids[0];
    }
    if (!s) {
        return 0;
    }
    switch (s->kind) {
    case STMT_BREAK_WHILE:
        snprintf(buf, sz, "__Lwh%dend", s->id);
        return 1;
    case STMT_SWITCH_BREAK:
        snprintf(buf, sz, "__switch_end_%d", s->id);
        return 1;
    case STMT_CONTINUE:
        if (s->op) {
            snprintf(buf, sz, "__Lwh%dcont", s->id);
        } else {
            snprintf(buf, sz, "__Lwh%d", s->id);
        }
        return 1;
    default:
        return 0;
    }
}

// `for (k = c0; k OP c1; step)` with int literals c0, c1 and c0 OP c1 true:
// the test on entry is known to pass, so the loop can test at the BOTTOM
// only, right after the step, and jump back while the condition holds -- no
// entry test, no JMP per turn. JIZ jumps on zero, so the bottom test is an
// expression that is zero exactly when the condition holds, with k as the
// RIGHT operand: oper_cmp then loads k first, and the peephole drops that
// LOD because the step's SET k left k in the acc (k < 10: LES 9; JIZ).
//   k < c  ->  (c-1) < k        k <= c  ->  c < k
//   k > c  ->  (c+1) > k        k >= c  ->  c > k
//   k != c ->  c == k           k == c  ->  c ^ k
// NULL when the loop is not of that form (the walker keeps the top test).
// init is the assignment that runs right before the loop: a for's own, or the
// statement before a while in its block (`k = 0; while (k < 10) ...`).
static expr_node *for_bottom_test(stmt_node *n, stmt_node *init) {
    expr_node *c = n->cond;
    if (!init || init->kind != STMT_ASSIGN || !c || c->kind != EXPR_BINOP) {
        return NULL;
    }
    if (!init->rhs || init->rhs->kind != EXPR_LITERAL || v_table[init->id].type != TY_INT) {
        return NULL;
    }
    expr_node *var = c->left, *lit = c->right;
    int op = c->op;
    if (var && var->kind == EXPR_LITERAL && lit && lit->kind == EXPR_VAR) { // c OP k: mirror
        expr_node *t = var;
        var = lit;
        lit = t;
        if (op == OP_LT) {
            op = OP_GT;
        } else if (op == OP_GT) {
            op = OP_LT;
        } else if (op == OP_LE) {
            op = OP_GE;
        } else if (op == OP_GE) {
            op = OP_LE;
        }
    }
    if (!var || var->kind != EXPR_VAR || var->id != init->id || !lit || lit->kind != EXPR_LITERAL) {
        return NULL;
    }
    typecheck_expr(init->rhs);
    typecheck_expr(lit);
    if (init->rhs->type != TY_INT || lit->type != TY_INT) {
        return NULL;
    }
    long long c0 = lit_val(v_table[init->rhs->id].name), c1 = lit_val(v_table[lit->id].name);
    long long max = (long long)((1ULL << (cfg.nubits - 1)) - 1); // largest int of the word
    if (c0 > max || c1 > max) {
        return NULL; // the word wraps it: holds is not the hardware's
    }
    int holds;
    long long k2;
    int op2;
    switch (op) {
    case OP_LT:
        holds = c0 < c1;
        op2 = OP_LT;
        k2 = c1 - 1;
        break;
    case OP_LE:
        holds = c0 <= c1;
        op2 = OP_LT;
        k2 = c1;
        break;
    case OP_GT:
        holds = c0 > c1;
        op2 = OP_GT;
        k2 = to_word(c1 + 1ULL);
        break;
    case OP_GE:
        holds = c0 >= c1;
        op2 = OP_GT;
        k2 = c1;
        break;
    case OP_NE:
        holds = c0 != c1;
        op2 = OP_EQ;
        k2 = c1;
        break;
    case OP_EQ:
        holds = c0 == c1;
        op2 = OP_XOR;
        k2 = c1;
        break;
    default:
        return NULL;
    }
    if (!holds || k2 < 0 || k2 > max) {
        return NULL; // a literal has no negative form
    }
    char buf[32];
    snprintf(buf, sizeof buf, "%lld", k2);
    return expr_binop(op2, expr_lit(TY_INT, lex_inum(buf)), expr_var(TY_INT, var->id));
}

// an int literal other than 0: a loop condition that is always true (while (1))
// an expression that writes no variable: no ++ and no call of a user function
// (which may write a global); the library's calls in an expression only read
static int rhs_keeps(expr_node *n) {
    if (!n) {
        return 1;
    }
    switch (n->kind) {
    case EXPR_LITERAL:
    case EXPR_VAR:
        return 1;
    case EXPR_BINOP:
    case EXPR_UNOP:
    case EXPR_ARRAY_INDEX:
    case EXPR_STDLIB_CALL:
        return rhs_keeps(n->left) && rhs_keeps(n->right);
    default:
        return 0;
    }
}

// true when the variable or array id appears anywhere in the tree
static int expr_reads(expr_node *n, int id) {
    if (!n) {
        return 0;
    }
    return n->id == id || expr_reads(n->left, id) || expr_reads(n->right, id);
}

// the name of an int or float array element for the acc peephole, "v[k]" or
// "m[(k-1)][j]": built from the index trees when they hold only int literals,
// scalar variables and operators, so that the same name means the same
// element as long as no instruction runs between the store and the read
// (global.c, acc_holds_elem). 0 when an index has any other node
// appends the formatted text to the key *b (a block of its own, never NULL)
static void key_cat(char **b, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char *t = xvasprintf(fmt, ap);
    va_end(ap);
    char *n = xasprintf("%s%s", *b, t);
    free(*b);
    free(t);
    *b = n;
}

static int elem_key_tree(expr_node *e, char **b) {
    if (!e) {
        return 0;
    }
    if (e->kind == EXPR_LITERAL || (e->kind == EXPR_VAR && v_table[e->id].dims == AR_NONE)) {
        if (e->kind == EXPR_LITERAL && v_table[e->id].type != TY_INT) {
            return 0;
        }
        key_cat(b, "%s", v_table[e->id].name);
        return 1;
    }
    if (e->kind != EXPR_BINOP) {
        return 0;
    }
    key_cat(b, "(");
    if (!elem_key_tree(e->left, b)) {
        return 0;
    }
    key_cat(b, "#%d#", e->op);
    if (!elem_key_tree(e->right, b)) {
        return 0;
    }
    key_cat(b, ")");
    return 1;
}

// the key in *b (the caller frees it, whatever the answer; NULL when 0 at once)
static int elem_key(int id, expr_node *i1, expr_node *i2, char **b) {
    *b = NULL;
    if (v_table[id].type != TY_INT && v_table[id].type != TY_FLOAT) {
        return 0;
    }
    *b = xasprintf("%s[", v_table[id].name);
    if (!elem_key_tree(i1, b)) {
        return 0;
    }
    if (i2) {
        key_cat(b, "][");
        if (!elem_key_tree(i2, b)) {
            return 0;
        }
    }
    key_cat(b, "]");
    return 1;
}

// a forward element read just emitted: name the element in the acc
// (acc_holds_elem keeps the name only when the read's LDI is the last
// instruction), so that a second read of it with nothing between that changes
// an index takes the acc: out(2, d[k][j]); if (d[k][j] < m) reads d once
static expr elem_read(expr_node *n, expr r) {
    char *key = NULL;
    if (r.id == 0 && elem_key(n->id, n->left, n->right, &key)) {
        acc_holds_elem(key);
    }
    free(key);
    return r;
}

// the name of a computed int index for the acc peephole, "[(ii#1#j)]": the
// brackets keep a SET from passing it on (global.c). 0 for a leaf, whose
// read costs no more than a PSH. The key in *b, as elem_key
static int idx_key(expr_node *ix, char **b) {
    *b = NULL;
    if (!ix || ix->kind == EXPR_LITERAL || ix->kind == EXPR_VAR) {
        return 0;
    }
    typecheck_expr(ix);
    if (ix->type != TY_INT) {
        return 0;
    }
    *b = xstrdup("[");
    if (!elem_key_tree(ix, b)) {
        return 0;
    }
    key_cat(b, "]");
    return 1;
}

static int is_const_true(expr_node *n) {
    return n && n->kind == EXPR_LITERAL && n->type == TY_INT && lit_val(v_table[n->id].name) != 0;
}

static int is_const_value(expr_node *n, double want) {
    if (!n || n->kind != EXPR_LITERAL) {
        return 0;
    }
    // Only a genuine scalar (int/float) literal can be the algebraic 0 or 1. A
    // comp literal (type 3/4/5) is NOT -- e.g. 1+2i has real part 1 but is not
    // the constant 1 -- so matching its real half here would wrongly fold
    // 1*x / x/1 / x+0 and drop the operation (e.g. (1+2i)*(3+4i) -> (3+4i)).
    if (n->type > TY_FLOAT) {
        return 0;
    }
    return atof(v_table[n->id].name) == want;
}

// Typecheck pass: walks bottom-up and annotates n->type on composite nodes
// whose type the parser leaves at 0 (BINOP, UNOP, STDLIB_CALL).
// Leaves (LITERAL / VAR / ARRAY_INDEX / PPLUS / FUNC_CALL) already carry the
// correct type, so the early-return makes the walk idempotent: a second call
// over the same subtree is O(1) per node. Codegen reads the annotation
// (is_real_exp, cond_expr, the walker's choices of a form).
void typecheck_expr(expr_node *n) {
    if (!n) {
        return;
    }
    if (n->type != TY_NONE) {
        return; // already typed (leaf, or prior pass)
    }

    typecheck_expr(n->left);
    typecheck_expr(n->right);
    for (int i = 0; i < n->n_args; i++) {
        typecheck_expr(n->args[i]);
    }

    int lt = n->left ? n->left->type : 0;
    int rt = n->right ? n->right->type : 0;

    switch (n->kind) {
    case EXPR_BINOP:
        switch (n->op) {
        // arithmetic: result type is max(left, right) where comp(3) > float(2) > int(1)
        case OP_ADD:
        case OP_SUB:
        case OP_MUL:
        case OP_DIV:
        case OP_MOD:
            n->type = (lt > rt) ? lt : rt;
            break;
        // comparisons / logical / bitwise / shifts all yield int
        case OP_LT:
        case OP_GT:
        case OP_EQ:
        case OP_GE:
        case OP_LE:
        case OP_NE:
        case OP_LAN:
        case OP_LOR:
        case OP_SHL:
        case OP_SHR:
        case OP_SSHR:
        case OP_AND:
        case OP_OR:
        case OP_XOR:
            n->type = TY_INT;
            break;
        default:
            break;
        }
        break;

    case EXPR_UNOP:
        switch (n->op) {
        case OP_NEG:
            n->type = lt;
            break; // preserves operand type
        case OP_LIN:
        case OP_INV:
            n->type = TY_INT;
            break; // int result
        default:
            break;
        }
        break;

    case EXPR_STDLIB_CALL:
        switch (n->op) {
        case OP_STD_IN:
            n->type = TY_INT;
            break;
        case OP_STD_FIN:
            n->type = TY_FLOAT;
            break;
        case OP_STD_CADE:
            n->type = TY_INT;
            break; // int   (x = cade(k);  takes x's type)
        case OP_STD_FCADE:
            n->type = TY_FLOAT;
            break; // float (x = fcade(k); takes x's type)
        case OP_STD_PST:
        case OP_STD_ABS:
            n->type = lt;
            break;
        case OP_STD_SIGN:
            n->type = rt;
            break;
        case OP_STD_MULH:
            n->type = TY_INT;
            break;
        case OP_STD_NRM:
            n->type = TY_INT;
            break;
        // these accept comp: comp argument -> comp result, real arg -> float
        case OP_STD_SQRT:
        case OP_STD_ATAN:
        case OP_STD_SIN:
        case OP_STD_COS:
        case OP_STD_TAN:
        case OP_STD_EXP:
        case OP_STD_LOG:
            n->type = (lt > TY_FLOAT) ? TY_COMP : TY_FLOAT;
            break;
        // real-only (reject comp) -> always float
        case OP_STD_COSH:
        case OP_STD_SINH:
        case OP_STD_TANH:
        case OP_STD_POW:
        case OP_STD_FLOOR:
        case OP_STD_CEIL:
        case OP_STD_ROUND:
            n->type = TY_FLOAT;
            break;
        case OP_STD_REAL:
        case OP_STD_IMAG:
        case OP_STD_FASE:
        case OP_STD_MOD2:
            n->type = TY_FLOAT;
            break;
        case OP_STD_COMP:
        case OP_STD_CONJ:
            n->type = TY_COMP;
            break;
        default:
            break;
        }
        break;

    case EXPR_DIRAC_PROD:
        // the element type of a product: comp > float > int, as the
        // arithmetic operators (an inner product <a|b> of two arrays of
        // one type has that type, as dirac.c computes it)
        n->type = (lt > rt) ? lt : rt;
        break;

    default:
        break;
    }
}

// ----------------------------------------------------------------------------
// shapes (Dirac notation) -----------------------------------------------------
// ----------------------------------------------------------------------------
// Every node gets (rows, cols): (1, 1) a number, (N, 1) a ket, (1, N) a bra,
// (N, M) a matrix, DIRAC_ANY a size the context decides. See
// docs/design/dirac-expressions.md section 3.2.

static int is_number(const expr_node *n) {
    return n->rows == 1 && n->cols == 1;
}
static int dim_fits(int a, int b) {
    return a == DIRAC_ANY || b == DIRAC_ANY || a == b;
}
static int dim_pick(int a, int b) {
    return a == DIRAC_ANY ? b : a;
}

// a shape in words, as the messages print it
static const char *shape_text(int rows, int cols, char *buf, size_t sz) {
    if (rows == 1 && cols == 1) {
        snprintf(buf, sz, "%s", MSG_SHAPE_NUMBER);
    } else if (cols == 1 && rows == DIRAC_ANY) {
        snprintf(buf, sz, "%s", MSG_SHAPE_ANY_VECTOR);
    } else if (cols == 1) {
        snprintf(buf, sz, MSG_SHAPE_VECTOR, rows);
    } else if (rows == 1) {
        snprintf(buf, sz, MSG_SHAPE_ROW, cols);
    } else if (rows == DIRAC_ANY || cols == DIRAC_ANY) {
        snprintf(buf, sz, "%s", MSG_SHAPE_ANY_MATRIX);
    } else {
        snprintf(buf, sz, MSG_SHAPE_MATRIX, rows, cols);
    }
    return buf;
}

static void shape_not_number(const expr_node *n) {
    char b[64];
    fatal(MSG_ERR_DIRAC_NOT_SCALAR, n->line, shape_text(n->rows, n->cols, b, sizeof b));
}

void shapecheck_expr(expr_node *n) {
    if (!n || n->rows != 0) {
        return; // checked already
    }

    shapecheck_expr(n->left);
    shapecheck_expr(n->right);
    for (int i = 0; i < n->n_args; i++) {
        shapecheck_expr(n->args[i]);
    }

    expr_node *L = n->left, *R = n->right;
    char b1[64], b2[64];

    switch (n->kind) {
    case EXPR_DIRAC_REF: {
        int id = n->id;
        char *name = strip_fn_prefix(v_table[id].name);
        if (v_table[id].type == TY_NONE) {
            fatal(MSG_ERR_DECL_FIRST, n->line, name);
        }
        if (n->op == DIRAC_ROLE_MAT) {
            if (v_table[id].dims != AR_2D) {
                fatal(MSG_ERR_NOT_A_MATRIX, n->line, name);
            }
            n->rows = v_table[id].size;
            n->cols = v_table[id].cols;
        } else {
            if (v_table[id].dims != AR_1D) {
                fatal(MSG_ERR_NOT_A_VECTOR, n->line, name);
            }
            n->rows = (n->op == DIRAC_ROLE_KET) ? v_table[id].size : 1;
            n->cols = (n->op == DIRAC_ROLE_KET) ? 1 : v_table[id].size;
        }
        return;
    }

    case EXPR_DIRAC_CONST:
        n->rows = DIRAC_ANY;
        n->cols = (n->op == DIRAC_EYE) ? DIRAC_ANY : 1;
        return;

    case EXPR_DIRAC_IN:
        n->rows = DIRAC_ANY;
        n->cols = 1;
        return;

    case EXPR_DIRAC_PROD:
        if (is_number(L)) {
            n->rows = R->rows;
            n->cols = R->cols;
        } else if (is_number(R)) {
            n->rows = L->rows;
            n->cols = L->cols;
        } else if (!dim_fits(L->cols, R->rows)) {
            fatal(MSG_ERR_DIRAC_PRODUCT_SHAPE, n->line, shape_text(L->rows, L->cols, b1, sizeof b1),
                  shape_text(R->rows, R->cols, b2, sizeof b2));
        } else {
            n->rows = L->rows;
            n->cols = R->cols;
        }
        return;

    case EXPR_BINOP:
        if ((n->op == OP_ADD || n->op == OP_SUB) && !(is_number(L) && is_number(R))) {
            if (!dim_fits(L->rows, R->rows) || !dim_fits(L->cols, R->cols)) {
                fatal(MSG_ERR_DIRAC_SUM_SHAPE, n->line, shape_text(L->rows, L->cols, b1, sizeof b1),
                      shape_text(R->rows, R->cols, b2, sizeof b2));
            }
            n->rows = dim_pick(L->rows, R->rows);
            n->cols = dim_pick(L->cols, R->cols);
            return;
        }
        break;

    case EXPR_UNOP:
        if (n->op == OP_NEG) {
            n->rows = L->rows;
            n->cols = L->cols;
            return;
        }
        break;

    default:
        break;
    }

    // everything else takes numbers and gives a number
    if (L && !is_number(L)) {
        shape_not_number(L);
    }
    if (R && !is_number(R)) {
        shape_not_number(R);
    }
    for (int i = 0; i < n->n_args; i++) {
        if (!is_number(n->args[i])) {
            shape_not_number(n->args[i]);
        }
    }
    n->rows = n->cols = 1;
}

// Sethi-Ullman labelling: how many hardware-stack slots the subtree needs
// while being evaluated. A leaf (var/literal) is a memory operand and needs
// none; a binop with two complex children needs one extra slot to hold the
// first result while the second is computed. Used only to choose the
// evaluation order of a commutative op (heavier child first -> fewer pushes /
// spills on the shallow NDSTAC stack). A heuristic: correctness never depends
// on it, because reordering is restricted to commutative ops.
static int is_expr_leaf(const expr_node *n) {
    return n && (n->kind == EXPR_LITERAL || n->kind == EXPR_VAR);
}

static int stack_need(expr_node *n) {
    if (!n) {
        return 0;
    }
    switch (n->kind) {
    case EXPR_LITERAL:
    case EXPR_VAR:
        return 0;
    case EXPR_UNOP:
        return stack_need(n->left);
    case EXPR_BINOP: {
        // A leaf operand is a memory operand (free); a non-leaf child must
        // go through the acc, so two complex children force one slot to
        // hold the first result while the second is computed -- even when
        // each child's own need is 0 (e.g. (c+d)+(e+f) needs 1).
        int leafL = is_expr_leaf(n->left), leafR = is_expr_leaf(n->right);
        if (leafL && leafR) {
            return 0; // a OP b
        }
        if (leafR) {
            return stack_need(n->left); // complexL OP leafR
        }
        if (leafL) {
            return stack_need(n->right); // leafL OP complexR
        }
        int l = stack_need(n->left), r = stack_need(n->right);
        return (l == r) ? l + 1 : (l > r ? l : r);
    }
    default:      // array index / pplus / stdlib / func call / Dirac
        return 1; // complex value -> conservatively one slot
    }
}

// Commutative integer ops whose acc+acc codegen is a *symmetric* stack op
// (S_ADD / S_MLT), so swapping operand evaluation order is value-preserving.
// Deliberately NOT float (reassociation would change rounding) and NOT the
// other commutative ops until their acc+acc paths are likewise confirmed.
static int commutative_int_binop(const expr_node *n) {
    return n->type == TY_INT && (n->op == OP_ADD || n->op == OP_MUL);
}

// does evaluating the subtree do something besides compute a value (a user
// call, a ++, an input read)? Swapping it with its sibling would then change
// what either side sees: C+- evaluates left to right.
static int has_side_effect(const expr_node *n) {
    if (!n) {
        return 0;
    }
    if (n->kind == EXPR_FUNC_CALL || n->kind == EXPR_PPLUS) {
        return 1;
    }
    if (n->kind == EXPR_STDLIB_CALL && (n->op == OP_STD_IN || n->op == OP_STD_FIN ||
                                        n->op == OP_STD_CADE || n->op == OP_STD_FCADE)) {
        return 1;
    }
    for (int k = 0; k < n->n_args; k++) {
        if (has_side_effect(n->args[k])) {
            return 1;
        }
    }
    return has_side_effect(n->left) || has_side_effect(n->right);
}

// A comp expression of sums, differences and products whose leaves are comp
// variables or comp array elements with a variable or a literal index (a
// product's factors leaves themselves) is computed part by part: the real part
// as a float expression over the leaves' parts, then the imaginary part. A sum
// keeps its shape in each part; a product a*b is ar*br - ai*bi and ar*bi +
// ai*br, the products and the order of oper_mult. The real part ends on the
// stack and the imaginary in the acc, the layout of a comp in the acc, and no
// comp is set aside in memory between two operations; the result has the bits
// of the comp forms.
#define PART_MAX 32
static int part_id[PART_MAX], part_type[PART_MAX], part_isar[PART_MAX], part_siz2[PART_MAX], part_k;
static expr_node *part_made[3 * PART_MAX];
static int part_n;

static int comp_part_leaf(const expr_node *n) {
    if (n->kind == EXPR_VAR) {
        return v_table[n->id].type == TY_COMP && v_table[n->id].dims == AR_NONE;
    }
    if (n->kind == EXPR_ARRAY_INDEX) {
        return v_table[n->id].type == TY_COMP && is_expr_leaf(n->left) &&
               (!n->right || is_expr_leaf(n->right));
    }
    return 0;
}

static int var_indexed(const expr_node *n) {
    return n->kind == EXPR_ARRAY_INDEX &&
           (n->left->kind != EXPR_LITERAL || (n->right && n->right->kind != EXPR_LITERAL));
}

// *leaves counts the leaves of one part's tree, each a v_table entry to put back
static int comp_partwise(const expr_node *n, int *leaves) {
    if (n->kind == EXPR_BINOP && (n->op == OP_ADD || n->op == OP_SUB)) {
        return comp_partwise(n->left, leaves) && comp_partwise(n->right, leaves);
    }
    // two elements indexed by a variable: each part loads the four indexes
    // again, a word more than the product of the two comps (22 against 21)
    if (n->kind == EXPR_BINOP && n->op == OP_MUL) {
        return comp_part_leaf(n->left) && comp_part_leaf(n->right) && (*leaves += 4) <= PART_MAX &&
               !(var_indexed(n->left) && var_indexed(n->right));
    }
    return comp_part_leaf(n) && ++*leaves <= PART_MAX;
}

static expr_node *part_node(const expr_node *from) {
    expr_node *n = xmalloc(sizeof *n);
    *n = *from;
    n->emitted = 0;
    n->rows = 1;
    n->cols = 1;
    part_made[part_n++] = n;
    return n;
}

static expr_node *part_bin(int op, expr_node *l, expr_node *r, const expr_node *at) {
    expr_node t = *at;
    t.kind = EXPR_BINOP;
    t.op = op;
    t.type = TY_FLOAT;
    t.left = l;
    t.right = r;
    t.args = NULL;
    t.n_args = 0;
    return part_node(&t);
}

// a leaf reading its part (v, or v_i) as a float, as real() and imag() of an
// array element do; the v_table entry is kept to be put back
static expr_node *part_leaf(const expr_node *l, int imag) {
    int id = l->id, part = imag ? get_img_id(id) : id, k = part_k++;
    part_id[k] = part;
    part_type[k] = v_table[part].type;
    part_isar[k] = v_table[part].dims;
    part_siz2[k] = v_table[part].cols;
    v_table[part].type = TY_FLOAT;
    v_table[part].dims = v_table[id].dims;
    v_table[part].cols = v_table[id].cols;
    v_table[id].used = 1;
    if (l->left) {
        l->left->emitted = 0;
    }
    if (l->right) {
        l->right->emitted = 0;
    }
    expr_node *n = part_node(l);
    n->id = part;
    n->type = TY_FLOAT;
    return n;
}

static expr_node *part_tree(const expr_node *n, int imag) {
    if (n->kind == EXPR_BINOP && n->op == OP_MUL) {
        const expr_node *a = n->left, *b = n->right;
        if (!imag) {
            return part_bin(OP_SUB, part_bin(OP_MUL, part_leaf(a, 0), part_leaf(b, 0), n),
                            part_bin(OP_MUL, part_leaf(a, 1), part_leaf(b, 1), n), n);
        } else {
            return part_bin(OP_ADD, part_bin(OP_MUL, part_leaf(a, 0), part_leaf(b, 1), n),
                            part_bin(OP_MUL, part_leaf(a, 1), part_leaf(b, 0), n), n);
        }
    }
    if (n->kind == EXPR_BINOP) {
        expr_node *l = part_tree(n->left, imag);
        return part_bin(n->op, l, part_tree(n->right, imag), n);
    }
    return part_leaf(n, imag);
}

// parts from..to (0 the real, 1 the imaginary): both, a comp in the acc; one,
// the float of that part, which is all real() and imag() of the expression need
static expr comp_partwise_emit(expr_node *n, int from, int to) {
    for (int imag = from; imag <= to; imag++) {
        part_k = 0;
        part_n = 0;
        ast_emit_expr(part_tree(n, imag));
        for (int k = part_k - 1; k >= 0; k--) {
            v_table[part_id[k]].type = part_type[k];
            v_table[part_id[k]].dims = part_isar[k];
            v_table[part_id[k]].cols = part_siz2[k];
        }
        for (int k = 0; k < part_n; k++) {
            free(part_made[k]);
        }
    }
    acc_live = 1;
    return expr_make(from == to ? TY_FLOAT : TY_COMP, 0);
}

// Constant folding. const_eval recursively evaluates a subtree as a
// compile-time int constant: it succeeds (returns 1, sets *val) only for an int
// literal, or + - * & | ^ << >> >>> of foldable constants whose result -- AT
// EVERY LEVEL -- stays within [-max, max] (the bitwise ops and the shifts take
// only non-negative operands). That guard is what makes the C-side arithmetic
// match the hardware: past it we bail and let the runtime op handle the
// wraparound. Float is never folded (the YANC float is not IEEE-bit-compatible);
// div/mod/comparison/logical ops are left to the runtime too.
static int const_eval(expr_node *n, long long *val) {
    if (!n) {
        return 0;
    }
    // Range that keeps the result both representable and emittable: a positive
    // result becomes a literal, a negative one a NEG_M of its magnitude (a
    // literal, so |r| must be <= max). max = signed max of NBMANT + NBEXPO + 1
    // bits, 32 by default; min = -max. In a narrower int-only word (#NUBITS 8
    // with no float format) that is still 32 bits, and a folded value past the
    // word is right anyway: + - * & | ^ wrap the same way modulo 2^NUBITS, and
    // the caller takes the result to the word before it becomes a literal
    // (issue #14, cmm_nubits8). Nothing may compare such a value at compile
    // time: for_bottom_test checks its literals against the word itself.
    // In long long, with NBMANT + NBEXPO held to 31 (a word of 32 bits, the
    // most asmcomp takes): every operand is then at most 2^31 - 1, so a sum, a
    // product or a shift by less than 31 stays defined, and the result is the
    // same where long has 32 bits (64-bit Windows) as where it has 64 (#94 J)
    int mb = cfg.nbmant + cfg.nbexpo < 0    ? 0
             : cfg.nbmant + cfg.nbexpo > 31 ? 31
                                            : cfg.nbmant + cfg.nbexpo;
    // past 32 bits the program is int only and the word itself is the limit;
    // there a sum, a product or a shift may pass 64 bits, so each is checked
    if (cfg.nubits > 32) {
        mb = cfg.nubits - 1;
    }
    long long max = (long long)((1ULL << mb) - 1);
    long long min = -max;

    if (n->kind == EXPR_LITERAL && n->type == TY_INT) {
        *val = lit_val(v_table[n->id].name);
        return *val >= 0; // 2^63, written -2^63, has no positive form
    }
    if (n->kind == EXPR_UNOP && n->op == OP_NEG) { // -(const)
        long long a;
        if (!const_eval(n->left, &a)) {
            return 0;
        }
        long long r = -a;
        if (r < min || r > max) {
            return 0;
        }
        *val = r;
        return 1;
    }
    if (n->kind == EXPR_BINOP) {
        long long a, b, r;
        if (!const_eval(n->left, &a) || !const_eval(n->right, &b)) {
            return 0;
        }
        switch (n->op) {
        case OP_ADD:
            if (__builtin_add_overflow(a, b, &r)) {
                return 0;
            }
            break;
        case OP_SUB:
            if (__builtin_sub_overflow(a, b, &r)) {
                return 0;
            }
            break;
        case OP_MUL:
            if (__builtin_mul_overflow(a, b, &r)) {
                return 0;
            }
            break;
        // bitwise only on non-negative operands -- a negative 2's-complement
        // operand's high bits beyond NUBITS would not match the hardware
        case OP_AND:
            if (a < 0 || b < 0) {
                return 0;
            }
            r = a & b;
            break;
        case OP_OR:
            if (a < 0 || b < 0) {
                return 0;
            }
            r = a | b;
            break;
        case OP_XOR:
            if (a < 0 || b < 0) {
                return 0;
            }
            r = a ^ b;
            break;
        // shifts the same way: a non-negative value, by less than the
        // word, where >> and >>> agree (the range check below stops a <<
        // that would reach the sign bit)
        case OP_SHL:
            if (a < 0 || b < 0 || b >= cfg.nubits - 1 || a > (max >> b)) {
                return 0;
            }
            r = a << b;
            break;
        case OP_SHR:
        case OP_SSHR:
            if (a < 0 || b < 0 || b >= cfg.nubits) {
                return 0;
            }
            r = a >> b;
            break;
        default:
            return 0;
        }
        if (r < min || r > max) {
            return 0;
        }
        *val = r;
        return 1;
    }
    return 0;
}

// Idempotent: a second call over the same node returns the first result
// instead of re-emitting. This guards against double-emission if a tree ever
// gets walked twice (shouldn't happen in the grammar today, but cheap to
// keep as a safety net).
expr ast_emit_expr(expr_node *n) {
    if (n && n->emitted) {
        return n->cached;
    }
    // save/restore emit_line so that when this call returns, the caller's
    // emit_line is what it set before recursing. That way an operator like
    //   oper_add(ast_emit_expr(L), ast_emit_expr(R))
    // emits the ADD with the binop's line, not whatever the last sub-walk
    // left behind.
    int saved_emit_line = ectx.emit_line;
    if (n) {
        ectx.emit_line = n->line;
    }
    // line_num drives the warning / MSG_INFO prints inside the emit helpers
    // (oper_*, builtin_*, arr_*, par_check, ...). Keep it in lock-step with the
    // node's source line during the walk so those messages report the right line
    // instead of the lexer's EOF position. The helpers print `line_num + 1` and
    // n->line was captured as `line_num + 1` at parse time, so set n->line - 1 to
    // reproduce exactly what a parse-time print would have shown. Restored on the
    // way out so parse-time diagnostics keep using the real lexer line.
    int saved_line_num = pctx.line_num;
    if (n) {
        pctx.line_num = n->line - 1;
    }
    typecheck_expr(n);  // annotate composite n->type before codegen
    shapecheck_expr(n); // a vector or a matrix has no place in a scalar result
    if (n && !is_number(n)) {
        shape_not_number(n);
    }
    expr e = ast_emit_expr_impl(n);
    if (n) {
        n->emitted = 1;
        n->cached = e;
    }
    ectx.emit_line = saved_emit_line;
    pctx.line_num = saved_line_num;
    return e;
}

static expr ast_emit_expr_impl(expr_node *n) {
    if (!n) {
        return expr_make(TY_NONE, 0);
    }

    switch (n->kind) {
    case EXPR_LITERAL:
        return num2exp(n->id, n->type);
    case EXPR_VAR:
        return id2exp(n->id);

    case EXPR_BINOP: {
        {
            int leaves = 0;
            if (n->type == TY_COMP && (n->op == OP_ADD || n->op == OP_SUB || n->op == OP_MUL) &&
                comp_partwise(n, &leaves)) {
                return comp_partwise_emit(n, 0, 1);
            }
        }
        // the square of an int or float element, v[k]*v[k]: read once,
        // PSH copies it to the stack and the product takes both
        if (n->op == OP_MUL && n->left->kind == EXPR_ARRAY_INDEX &&
            n->right->kind == EXPR_ARRAY_INDEX && n->left->op == 0 && n->right->op == 0) {
            char *k1 = NULL, *k2 = NULL;
            typecheck_expr(n);
            int same = (n->type == TY_INT || n->type == TY_FLOAT) && n->left->type == n->type &&
                       elem_key(n->left->id, n->left->left, n->left->right, &k1) &&
                       elem_key(n->right->id, n->right->left, n->right->right, &k2) &&
                       strcmp(k1, k2) == 0;
            free(k1);
            free(k2);
            if (same) {
                ast_emit_expr(n->left);
                add_instr("PSH\n");
                add_instr(n->type == TY_FLOAT ? "SF_MLT\n" : "S_MLT\n");
                acc_live = 1;
                return expr_make(n->type, 0);
            }
        }

        // Algebraic identity folding (constant operand drops out, surviving
        // subtree is emitted directly). Only fire when the surviving
        // operand's type matches the binop's result type - otherwise a
        // hidden int->float / float->comp promotion would be lost.
        switch (n->op) {
        case OP_ADD:
            if (is_const_value(n->right, 0.0) && n->left->type == n->type) {
                return ast_emit_expr(n->left);
            }
            if (is_const_value(n->left, 0.0) && n->right->type == n->type) {
                return ast_emit_expr(n->right);
            }
            break;
        case OP_SUB:
            if (is_const_value(n->right, 0.0) && n->left->type == n->type) {
                return ast_emit_expr(n->left);
            }
            break;
        case OP_MUL:
            if (is_const_value(n->right, 1.0) && n->left->type == n->type) {
                return ast_emit_expr(n->left);
            }
            if (is_const_value(n->left, 1.0) && n->right->type == n->type) {
                return ast_emit_expr(n->right);
            }
            break;
        case OP_DIV:
            if (is_const_value(n->right, 1.0) && n->left->type == n->type) {
                return ast_emit_expr(n->left);
            }
            break;
        }

        // Constant folding: a fully-constant int subtree collapses to one
        // literal. A non-negative result is just that literal (num2exp,
        // no emit); a negative one has no literal form, so it becomes a
        // NEG_M of its magnitude via oper_neg (e.g. 3-5 -> NEG_M 2). The
        // value is first taken to the word, as the hardware would wrap it
        // (100 + 100 at #NUBITS 8 is -56), so the literal fits the word;
        // the most negative int is NEG_M of 2^(NUBITS-1), as for 0x80.
        {
            long long cval;
            if (const_eval(n, &cval)) {
                char buf[32];
                cval = to_word(cval);
                if (cval == to_word((long long)(1ULL << (cfg.nubits - 1)))) {
                    return oper_neg(num2exp(inum_min_id(), TY_INT));
                }
                if (cval >= 0) {
                    snprintf(buf, sizeof buf, "%lld", cval);
                    return num2exp(lex_inum(buf), TY_INT);
                }
                snprintf(buf, sizeof buf, "%lld", -cval);
                return oper_neg(num2exp(lex_inum(buf), TY_INT));
            }
        }

        // a + (b ± c) and a - (b ± c) in int, b and c leaves: (a + b) ± c
        // and (a - b) ∓ c, since an int sum wraps the same in any order.
        // The parts are taken in the same order, a, b, c, and the partial
        // sum stays in the acc instead of going to the stack: k*75 + (j-1)
        // is ADD j; ADD -1, not P_NEG_M 1; ADD j; S_ADD. A leaf a gains
        // only in a difference: x - (y + 1) is NEG_M y; ADD x; ADD -1
        if (n->type == TY_INT && (n->op == OP_ADD || n->op == OP_SUB) &&
            (!is_expr_leaf(n->left) || n->op == OP_SUB) && n->left->type == TY_INT &&
            n->right->kind == EXPR_BINOP && n->right->type == TY_INT &&
            (n->right->op == OP_ADD || n->right->op == OP_SUB) && is_expr_leaf(n->right->left) &&
            is_expr_leaf(n->right->right) && n->right->left->type == TY_INT &&
            n->right->right->type == TY_INT) {
            // two new nodes over the same subtrees, which other trees may
            // share (a matrix element's linear index): only the new ones go
            expr_node *r = n->right;
            expr_node *ab = expr_binop(n->op, n->left, r->left);                       // a ± b
            expr_node *t = expr_binop(n->op == r->op ? OP_ADD : OP_SUB, ab, r->right); // then ± c
            ab->type = t->type = TY_INT;
            ab->line = t->line = n->line;
            expr e = ast_emit_expr(t);
            ab->left = ab->right = t->left = t->right = NULL;
            expr_free(ab);
            expr_free(t);
            return e;
        }

        // the mirror, (b ± c) + a and (b ± c) - a, a computed: (a + b) ± c
        // and (-a + b) ± c. Here a goes first, so only when computing it
        // changes nothing b or c could read (no call, ++ or input)
        if (n->type == TY_INT && (n->op == OP_ADD || n->op == OP_SUB) && !is_expr_leaf(n->right) &&
            n->right->type == TY_INT && !has_side_effect(n->right) && n->left->kind == EXPR_BINOP &&
            n->left->type == TY_INT && (n->left->op == OP_ADD || n->left->op == OP_SUB) &&
            is_expr_leaf(n->left->left) && is_expr_leaf(n->left->right) &&
            n->left->left->type == TY_INT && n->left->right->type == TY_INT) {
            expr_node *l = n->left;
            expr_node *a = n->op == OP_SUB ? expr_unop(OP_NEG, n->right) : n->right; // ±a
            expr_node *ab = expr_binop(OP_ADD, a, l->left);                          // ±a + b
            expr_node *t = expr_binop(l->op, ab, l->right);                          // then ± c
            a->type = ab->type = t->type = TY_INT;
            a->line = ab->line = t->line = n->line;
            expr e = ast_emit_expr(t);
            if (a != n->right) {
                a->left = NULL;
                expr_free(a);
            }
            ab->left = ab->right = t->left = t->right = NULL;
            expr_free(ab);
            expr_free(t);
            return e;
        }

        // Sethi-Ullman ordering: for a commutative int op, evaluate the
        // heavier subtree first so its result spends less time pushed on
        // the stack (fewer pushes / spills). a/b stay bound to left/right,
        // so the dispatch below is unchanged; S_ADD / S_MLT are symmetric
        // so the swapped acc+acc order yields the same value.
        expr a, b;
        if (commutative_int_binop(n) && stack_need(n->right) > stack_need(n->left) &&
            !has_side_effect(n->left) && !has_side_effect(n->right)) {
            b = ast_emit_expr(n->right);
            a = ast_emit_expr(n->left);
        } else {
            a = ast_emit_expr(n->left);
            b = ast_emit_expr(n->right);
        }
        // both operands in memory and the acc already holding the right
        // one (s = s + t after SET t): swap them, so the load the
        // operator emits first is the one the peephole drops (ADD s, not
        // LOD s; ADD t). Only ops whose result is the same word either
        // way round:
        // - int + * & | ^ == && || of two variables (with a literal the
        //   int operators already put the variable first: 0 ^ k is
        //   LOD k; XOR 0);
        // - float + and * of two floats, variables or literals (4.0*y
        //   after SET y is F_MLT 4.0): F_ADD and F_MLT give the same word
        //   with their operands swapped, simulated on 3000 random pairs
        //   at each #FROUND level (issue #69, 2026-11-02)
        int swap_int = n->left->kind == EXPR_VAR && n->right->kind == EXPR_VAR &&
                       a.type == TY_INT && b.type == TY_INT &&
                       (n->op == OP_ADD || n->op == OP_MUL || n->op == OP_AND || n->op == OP_OR ||
                        n->op == OP_XOR || n->op == OP_EQ || n->op == OP_LAN || n->op == OP_LOR);
        int swap_flt = (n->left->kind == EXPR_VAR || n->left->kind == EXPR_LITERAL) &&
                       (n->right->kind == EXPR_VAR || n->right->kind == EXPR_LITERAL) &&
                       a.type == TY_FLOAT && b.type == TY_FLOAT &&
                       (n->op == OP_ADD || n->op == OP_MUL);
        if (acc_live == 0 && a.id != 0 && b.id != 0 && (swap_int || swap_flt) &&
            acc_holds(v_table[b.id].name) && !acc_holds(v_table[a.id].name)) {
            expr t = a;
            a = b;
            b = t;
        }
        switch (n->op) {
        case OP_ADD:
            return oper_add(a, b);
        case OP_SUB:
            return oper_sub(a, b);
        case OP_MUL:
            return oper_mult(a, b);
        case OP_DIV:
            return oper_div(a, b);
        case OP_MOD:
            return oper_mod(a, b);
        case OP_LT:
            return oper_cmp(a, b, 0);
        case OP_GT:
            return oper_cmp(a, b, 1);
        case OP_EQ:
            return oper_cmp(a, b, 2);
        case OP_GE:
            return oper_ge(a, b);
        case OP_LE:
            return oper_le(a, b);
        case OP_NE:
            return oper_ne(a, b);
        case OP_LAN:
            return oper_logic(a, b, 0);
        case OP_LOR:
            return oper_logic(a, b, 1);
        case OP_SHL:
            return oper_shift(a, b, 0);
        case OP_SHR:
            return oper_shift(a, b, 1);
        case OP_SSHR:
            return oper_shift(a, b, 2);
        case OP_AND:
            return oper_bitw(a, b, 0);
        case OP_OR:
            return oper_bitw(a, b, 1);
        case OP_XOR:
            return oper_bitw(a, b, 2);
        default:
            break;
        }
        break;
    }

    case EXPR_UNOP: {
        expr a = ast_emit_expr(n->left);
        switch (n->op) {
        case OP_NEG:
            return oper_neg(a);
        case OP_LIN:
            return oper_lin(a);
        case OP_INV:
            return oper_inv(a);
        default:
            break;
        }
        break;
    }

    case EXPR_ARRAY_INDEX: {
        // the element an indexed store has just left in the acc: no read
        if (acc_live == 0 && n->op == 0) {
            char *key;
            int held = elem_key(n->id, n->left, n->right, &key) && acc_holds(key);
            free(key);
            if (held) {
                acc_live = 1;
                return expr_make(v_table[n->id].type, 0);
            }
        }
        // Constant 1D index: read directly with LOD_V (offset baked into
        // the address), skipping the index materialise + indirect LDI; a
        // comp array reads both halves that way. A reversed index v[k)
        // is the same word the hardware reads: the low #FFTSIZ bits of k
        // reversed, the others kept (core.sv rel_addr). 2D falls through
        // to the indirect path.
        if (!n->right && n->left->kind == EXPR_LITERAL && v_table[n->id].type >= TY_INT &&
            v_table[n->id].type <= TY_COMP) {
            typecheck_expr(n->left);
            if (n->left->type == TY_INT) {
                int k = lit_int(v_table[n->left->id].name);
                if (n->op) {
                    int low = 0;
                    for (int b = 0; b < cfg.fftsiz; b++) {
                        if (k & (1 << b)) {
                            low |= 1 << (cfg.fftsiz - 1 - b);
                        }
                    }
                    k = (k & ~((1 << cfg.fftsiz) - 1)) | low;
                }
                return arr_1d2exp_const(n->id, k, AR_1D);
            }
        }
        // two constant indexes of a matrix: one constant offset, row by row
        if (n->right && n->left->kind == EXPR_LITERAL && n->right->kind == EXPR_LITERAL &&
            v_table[n->id].dims == AR_2D && v_table[n->id].type >= TY_INT &&
            v_table[n->id].type <= TY_COMP) {
            typecheck_expr(n->left);
            typecheck_expr(n->right);
            if (n->left->type == TY_INT && n->right->type == TY_INT) {
                int r = lit_int(v_table[n->left->id].name), c = lit_int(v_table[n->right->id].name);
                const_index_check(n->id, r, v_table[n->id].size);
                const_index_check(n->id, c, v_table[n->id].cols);
                return arr_1d2exp_const(n->id, r * v_table[n->id].cols + c, AR_2D);
            }
        }
        // a matrix element whose column index is computed: row * row length +
        // column is one int expression, the column computed over the pushed
        // row, and the element is read as from a vector; arr_2d_index would
        // set the column aside in memory to multiply the row
        if (n->right && !is_expr_leaf(n->right) && v_table[n->id].dims == AR_2D) {
            typecheck_expr(n->left);
            typecheck_expr(n->right);
            if (n->left->type == TY_INT && n->right->type == TY_INT) {
                char b[16];
                snprintf(b, sizeof b, "%d", v_table[n->id].cols);
                expr_node *s = expr_lit(TY_INT, lex_inum(b));
                expr_node *m = expr_binop(OP_MUL, n->left, s);
                expr_node *a = expr_binop(OP_ADD, m, n->right);
                char *key = NULL;
                expr e;
                // the index the store of this statement left in the acc
                int held = acc_live == 1 && idx_key(a, &key) && acc_holds(key);
                free(key);
                if (held) {
                    add_instr("PSH\n");
                    e = expr_make(TY_INT, 0);
                } else {
                    e = ast_emit_expr(a);
                }
                free(a);
                free(m);
                free(s);
                v_table[n->id].dims = AR_1D;
                expr r = arr_1d2exp(n->id, e, 0);
                v_table[n->id].dims = AR_2D;
                return elem_read(n, r);
            }
        }
        // a computed index the store of this statement left in the acc:
        // PSH pushes what was pending and leaves the index for the LDI
        if (!n->right && n->op == 0 && acc_live == 1) {
            char *key;
            int held = idx_key(n->left, &key) && acc_holds(key);
            free(key);
            if (held) {
                add_instr("PSH\n");
                return elem_read(n, arr_1d2exp(n->id, expr_make(TY_INT, 0), 0));
            }
        }
        expr idx1 = ast_emit_expr(n->left);
        if (n->right) {
            expr idx2 = ast_emit_expr(n->right);
            return elem_read(n, arr_2d2exp(n->id, idx1, idx2));
        }
        if (n->op) {
            return arr_1d2exp(n->id, idx1, n->op); // reversed: not named
        }
        return elem_read(n, arr_1d2exp(n->id, idx1, 0));
    }

    case EXPR_PPLUS: {
        // the postfix form's value is the old one, the prefix form's the new
        int old = !(n->op & STEP_PRE), dec = n->op & STEP_DEC;
        if (!n->left) {
            return pplus2exp(n->id, old, dec);
        }
        if (!n->right) {
            expr idx = ast_emit_expr(n->left);
            return pplus1d2exp(n->id, idx, old, dec);
        }
        expr i1 = ast_emit_expr(n->left);
        expr i2 = ast_emit_expr(n->right);
        return pplus2d2exp(n->id, i1, i2, old, dec);
    }

    case EXPR_STDLIB_CALL: {
        switch (n->op) {
        case OP_STD_IN:
            return builtin_in(n->id);
        case OP_STD_FIN:
            return builtin_fin(n->id);
        // inside an expression, an index or an argument (the whole
        // right-hand side of an assignment is taken by STMT_ASSIGN)
        case OP_STD_CADE:
            return builtin_cade_expr(TY_INT, n->id);
        case OP_STD_FCADE:
            return builtin_cade_expr(TY_FLOAT, n->id);
        case OP_STD_PST: {
            expr a = ast_emit_expr(n->left);
            return builtin_pst(a);
        }
        case OP_STD_ABS: {
            expr a = ast_emit_expr(n->left);
            return builtin_abs(a);
        }
        case OP_STD_SIGN: {
            expr a = ast_emit_expr(n->left);
            expr b = ast_emit_expr(n->right);
            return builtin_sign(a, b);
        }
        case OP_STD_MULH: {
            expr a = ast_emit_expr(n->left);
            expr b = ast_emit_expr(n->right);
            return builtin_mulh(a, b);
        }
        case OP_STD_NRM: {
            expr a = ast_emit_expr(n->left);
            return builtin_norm(a);
        }
        case OP_STD_SQRT: {
            expr a = ast_emit_expr(n->left);
            return builtin_sqrt(a);
        }
        case OP_STD_ATAN: {
            expr a = ast_emit_expr(n->left);
            return builtin_atan(a);
        }
        case OP_STD_SIN: {
            expr a = ast_emit_expr(n->left);
            return builtin_sin(a);
        }
        case OP_STD_COS: {
            expr a = ast_emit_expr(n->left);
            return builtin_cos(a);
        }
        case OP_STD_TAN: {
            expr a = ast_emit_expr(n->left);
            return builtin_tan(a);
        }
        case OP_STD_COSH: {
            expr a = ast_emit_expr(n->left);
            return builtin_cosh(a);
        }
        case OP_STD_SINH: {
            expr a = ast_emit_expr(n->left);
            return builtin_sinh(a);
        }
        case OP_STD_TANH: {
            expr a = ast_emit_expr(n->left);
            return builtin_tanh(a);
        }
        case OP_STD_EXP: {
            expr a = ast_emit_expr(n->left);
            return builtin_exp(a);
        }
        case OP_STD_LOG: {
            expr a = ast_emit_expr(n->left);
            return builtin_log(a);
        }
        case OP_STD_POW: {
            expr a = ast_emit_expr(n->left);
            expr b = ast_emit_expr(n->right);
            return builtin_pow(a, b);
        }
        case OP_STD_FLOOR: {
            expr a = ast_emit_expr(n->left);
            return builtin_floor(a);
        }
        case OP_STD_CEIL: {
            expr a = ast_emit_expr(n->left);
            return builtin_ceil(a);
        }
        case OP_STD_ROUND: {
            expr a = ast_emit_expr(n->left);
            return builtin_round(a);
        }
        case OP_STD_REAL:
        case OP_STD_IMAG:
            // a part of a comp array element: the array of that part (v, or
            // v_i) is read as a float array, the other one not at all
            if (n->left->kind == EXPR_ARRAY_INDEX && v_table[n->left->id].type == TY_COMP) {
                int id = n->left->id, part = (n->op == OP_STD_IMAG) ? get_img_id(id) : id;
                int t0 = v_table[part].type, a0 = v_table[part].dims, s0 = v_table[part].cols;
                v_table[part].type = TY_FLOAT;
                v_table[part].dims = v_table[id].dims;
                v_table[part].cols = v_table[id].cols;
                n->left->id = part;
                expr a = ast_emit_expr(n->left);
                n->left->id = id;
                v_table[part].type = t0;
                v_table[part].dims = a0;
                v_table[part].cols = s0;
                v_table[id].used = 1;
                return a;
            }
            // a part of sums and products of comp variables and elements:
            // only that part
            {
                int leaves = 0, re = (n->op == OP_STD_REAL);
                typecheck_expr(n->left);
                if (n->left->kind == EXPR_BINOP && n->left->type == TY_COMP &&
                    comp_partwise(n->left, &leaves)) {
                    return comp_partwise_emit(n->left, !re, !re);
                }
            }
            if (n->op == OP_STD_REAL) {
                expr a = ast_emit_expr(n->left);
                return builtin_real(a);
            } else {
                expr a = ast_emit_expr(n->left);
                return builtin_imag(a);
            }
        case OP_STD_COMP: {
            expr a = ast_emit_expr(n->left);
            expr b = ast_emit_expr(n->right);
            return builtin_comp(a, b);
        }
        case OP_STD_FASE: {
            expr a = ast_emit_expr(n->left);
            return builtin_fase(a);
        }
        case OP_STD_MOD2: {
            expr a = ast_emit_expr(n->left);
            return builtin_mod2(a);
        }
        case OP_STD_CONJ: {
            expr a = ast_emit_expr(n->left);
            return builtin_conj(a);
        }
        default:
            break;
        }
        break;
    }

    case EXPR_FUNC_CALL: {
        // save/restore the per-call globals so nested calls behave
        int saved_fun_id = fun_id;
        fun_id = n->id;

        for (int i = 0; i < n->n_args; i++) {
            expr a = ast_emit_expr(n->args[i]);
            par_check(a, i);
            acc_live = 1;
        }

        // no argument pushed the acc: a live partial result (x+5 in
        // (x+5) - f()) must be pushed by hand, or the call overwrites it
        if (n->n_args == 0 && acc_live) {
            add_instr("PSH\n");
        }
        add_instr("CAL %s\n", v_table[n->id].name);
        v_table[n->id].used = 1;
        fun_call_edge(ectx.emit_fid, n->id, ectx.emit_line); // for check_rec (functions.c)
        acc_live = (n->type == TY_NONE) ? 0 : 1;

        fun_id = saved_fun_id;
        return expr_make(n->type, 0);
    }

    case EXPR_DIRAC_PROD: // a number from the Dirac notation: <a|b>, <a|M|b>
        return dirac_number(n);

    case EXPR_DIRAC_ELEM: // the pieces of an element computed in loops (dirac.c)
        return dirac_elem_emit(n);
    case EXPR_DIRAC_SUM:
        return dirac_sum_emit(n);

    case EXPR_DIRAC_REF: // not a number: stopped by shapecheck_expr
    case EXPR_DIRAC_CONST:
    case EXPR_DIRAC_IN:
        break;
    }
    char *where = xasprintf("ast_emit_expr, kind %d op %d", n->kind, n->op);
    fatal(MSG_ERR_INTERNAL, where, n->line);
}

// ----------------------------------------------------------------------------
// statement AST --------------------------------------------------------------
// ----------------------------------------------------------------------------
//
// Each top-level statement reduces into a stmt_node and the grammar appends
// it to the current body's STMT_BLOCK via stmt_append. The walker fires
// at body close (func_ret / if_stmt / if_fim / while_stmt / end_switch) and
// emits every kid in source order.

static stmt_node *snode_new(stmt_kind k) {
    stmt_node *n = xcalloc(1, sizeof(*n));
    n->kind = k;
    n->line = pctx.line_num + 1;
    return n;
}

stmt_node *stmt_assign(int id, expr_node *rhs) {
    stmt_node *n = snode_new(STMT_ASSIGN);
    n->id = id;
    n->rhs = rhs;
    return n;
}

stmt_node *stmt_pplus(int id, expr_node *idx, expr_node *idx2, int step) {
    const_write_check(id);
    stmt_node *n = snode_new(STMT_PPLUS);
    n->id = id;
    n->idx = idx;
    n->idx2 = idx2;
    n->op = step; // STEP_DEC for --
    return n;
}

stmt_node *stmt_array_assign(int id, expr_node *idx, expr_node *idx2, expr_node *rhs, int fft) {
    const_write_check(id);
    stmt_node *n = snode_new(STMT_ARRAY_ASSIGN);
    n->id = id;
    n->idx = idx;
    n->idx2 = idx2;
    n->rhs = rhs;
    n->op = fft;
    return n;
}

// a fresh copy of a subtree, not yet emitted (the walker caches a node's
// result, and stmt_free frees each tree a statement holds)
static expr_node *expr_clone(const expr_node *n) {
    if (!n) {
        return NULL;
    }
    expr_node *c = xcalloc(1, sizeof(*c));
    *c = *n;
    c->left = expr_clone(n->left);
    c->right = expr_clone(n->right);
    c->args = NULL;
    if (n->n_args) {
        c->args = xcalloc(n->n_args, sizeof(*c->args));
        for (int k = 0; k < n->n_args; k++) {
            c->args[k] = expr_clone(n->args[k]);
        }
    }
    c->emitted = 0;
    return c;
}

// x op= e (#208): the right-hand side x op (e), x given as a tree
static expr_node *opassign_rhs(int op, expr_node *x, expr_node *e) {
    return (op == OP_ADD || op == OP_SUB) ? expr_addsub(op, x, e) : expr_binop(op, x, e);
}

// x op= e is the assignment x = x op (e): its words, and every check and
// conversion of an assignment
stmt_node *stmt_opassign(int id, int op, expr_node *rhs) {
    return stmt_assign(id, opassign_rhs(op, expr_var(v_table[id].type, id), rhs));
}

// v[k] op= e is v[k] = v[k] op (e), the element read at a copy of k. k is
// then computed twice, so it must do nothing but give a value: a call, a ++
// or an input read in it would happen twice
stmt_node *stmt_opassign_array(int id, expr_node *idx, expr_node *idx2, int op, expr_node *rhs) {
    if (has_side_effect(idx) || has_side_effect(idx2)) {
        fatal(MSG_ERR_OPASSIGN_INDEX, pctx.line_num + 1, strip_fn_prefix(v_table[id].name));
    }
    expr_node *el = expr_array_index(v_table[id].type, id, 0, expr_clone(idx), expr_clone(idx2));
    return stmt_array_assign(id, idx, idx2, opassign_rhs(op, el, rhs), 0);
}

stmt_node *stmt_return(expr_node *rhs) {
    stmt_node *n = snode_new(STMT_RETURN);
    n->rhs = rhs;
    return n;
}

stmt_node *stmt_out(int port, expr_node *rhs, int fout_flag) {
    stmt_node *n = snode_new(STMT_OUT);
    n->id = port;
    n->rhs = rhs;
    n->op = fout_flag;
    return n;
}

stmt_node *stmt_toma(int k, expr_node *rhs) {
    stmt_node *n = snode_new(STMT_TOMA);
    n->id = k; // the link number
    n->rhs = rhs;
    return n;
}

stmt_node *stmt_in_array(int port, int arr) {
    stmt_node *n = snode_new(STMT_IN_ARRAY);
    n->id = port;
    n->id2 = arr;
    return n;
}

stmt_node *stmt_cade_array(int k, int arr) {
    stmt_node *n = snode_new(STMT_CADE_ARRAY);
    n->id = k; // the link number
    n->id2 = arr;
    return n;
}

stmt_node *stmt_copy(expr_node *rhs, int dst_id) {
    stmt_node *n = snode_new(STMT_COPY);
    n->id = dst_id;
    n->rhs = rhs;
    return n;
}

stmt_node *stmt_void_call(expr_node *call) {
    stmt_node *n = snode_new(STMT_VOID_CALL);
    n->rhs = call;
    return n;
}

stmt_node *stmt_dire_inter(void) {
    itr_seen = 1;
    return snode_new(STMT_DIRE_INTER);
}

stmt_node *stmt_dire_toaqui(void) {
    return snode_new(STMT_DIRE_TOAQUI);
}

// ----------------------------------------------------------------------------
// Dirac linear-algebra constructors ------------------------------------------
// ----------------------------------------------------------------------------

stmt_node *stmt_dirac(int dst, expr_node *rhs) {
    const_write_check(dst);
    stmt_node *n = snode_new(STMT_DIRAC);
    n->id = dst;
    n->rhs = rhs;
    return n;
}

stmt_node *stmt_dirac_shift(int dst, expr_node *c, int a) {
    const_write_check(dst);
    const_write_check(a);
    stmt_node *n = snode_new(STMT_DIRAC_SHIFT);
    n->id = dst;
    n->id2 = a;
    n->rhs = c;
    return n;
}

// ----------------------------------------------------------------------------
// STMT_BLOCK + stmt_list scaffold stack --------------------------------------
// ----------------------------------------------------------------------------

static stmt_node *stmt_block(void) {
    return snode_new(STMT_BLOCK);
}

void stmt_block_push(stmt_node *blk, stmt_node *kid) {
    if (blk->kids_n + 1 > blk->kids_cap) {
        int new_cap = blk->kids_cap ? blk->kids_cap * 2 : 8;
        stmt_node **t = xrealloc(blk->kids, (size_t)new_cap * sizeof(*t));
        blk->kids = t;
        blk->kids_cap = new_cap;
    }
    blk->kids[blk->kids_n++] = kid;
}

static stmt_node **stmt_list_stack = NULL;
static int stmt_list_stack_n = 0;
static int stmt_list_stack_cap = 0;

void stmt_list_open(void) {
    if (stmt_list_stack_n + 1 > stmt_list_stack_cap) {
        int new_cap = stmt_list_stack_cap ? stmt_list_stack_cap * 2 : 8;
        stmt_node **t = xrealloc(stmt_list_stack, (size_t)new_cap * sizeof(*t));
        stmt_list_stack = t;
        stmt_list_stack_cap = new_cap;
    }
    stmt_list_stack[stmt_list_stack_n++] = stmt_block();
}

stmt_node *stmt_list_close(void) {
    if (stmt_list_stack_n == 0) {
        return NULL;
    }
    return stmt_list_stack[--stmt_list_stack_n];
}

stmt_node *stmt_list_top(void) {
    if (stmt_list_stack_n == 0) {
        return NULL;
    }
    return stmt_list_stack[stmt_list_stack_n - 1];
}

// ----------------------------------------------------------------------------
// compound control-flow constructors -----------------------------------------
// ----------------------------------------------------------------------------

// Each is made when its header is parsed (control_flow.c); the bodies, the
// do-while's condition and the switch's case count are filled in later, when
// the parser reaches them, and start empty (snode_new zeroes the node)

stmt_node *stmt_if(int label, expr_node *cond) {
    stmt_node *n = snode_new(STMT_IF);
    n->id = label;
    n->cond = cond;
    return n;
}

stmt_node *stmt_while(int label, expr_node *cond) {
    stmt_node *n = snode_new(STMT_WHILE);
    n->id = label;
    n->cond = cond;
    return n;
}

stmt_node *stmt_do(int label) {
    stmt_node *n = snode_new(STMT_DO);
    n->id = label;
    return n;
}

stmt_node *stmt_switch(int swit_id, expr_node *cond) {
    stmt_node *n = snode_new(STMT_SWITCH);
    n->id = swit_id;
    n->cond = cond;
    return n;
}

stmt_node *stmt_case_label(int swit_id, int case_idx, int val_id, int val_type) {
    stmt_node *n = snode_new(STMT_CASE_LABEL);
    n->id = swit_id;
    n->id2 = case_idx;
    n->id3 = val_id;
    n->id4 = val_type;
    return n;
}

stmt_node *stmt_default_label(int swit_id, int case_idx) {
    stmt_node *n = snode_new(STMT_DEFAULT_LABEL);
    n->id = swit_id;
    n->id2 = case_idx;
    return n;
}

stmt_node *stmt_switch_break(int swit_id) {
    stmt_node *n = snode_new(STMT_SWITCH_BREAK);
    n->id = swit_id;
    return n;
}

stmt_node *stmt_break_while(int while_label) {
    stmt_node *n = snode_new(STMT_BREAK_WHILE);
    n->id = while_label;
    return n;
}

stmt_node *stmt_continue(int loop_label, int cont_lbl) {
    stmt_node *n = snode_new(STMT_CONTINUE);
    n->id = loop_label;
    n->op = cont_lbl; // 1 -> jump to Lwh<n>cont (for step / do-while test); 0 -> loop top
    return n;
}

stmt_node *stmt_declar_arr_1d(int id_var, int id_arg, int id_fname) {
    stmt_node *n = snode_new(STMT_DECLAR_ARR_1D);
    n->id = id_var;
    n->id2 = id_arg;
    n->id3 = id_fname;
    return n;
}

stmt_node *stmt_declar_arr_2d(int id_var, int id_x, int id_y, int id_fname) {
    stmt_node *n = snode_new(STMT_DECLAR_ARR_2D);
    n->id = id_var;
    n->id2 = id_x;
    n->id3 = id_y;
    n->id4 = id_fname;
    return n;
}

stmt_node *stmt_declar_dirac(int id_var, int id_N, expr_node *rhs) {
    stmt_node *n = snode_new(STMT_DECLAR_DIRAC);
    n->id = id_var;
    n->id2 = id_N;
    n->rhs = rhs;
    return n;
}

stmt_node *stmt_func_header(int func_id, int *params, int n_params) {
    stmt_node *n = snode_new(STMT_FUNC_HEADER);
    n->id = func_id;
    n->params = params;
    n->n_params = n_params;
    return n;
}

stmt_node *stmt_directive(const char *dir, int id) {
    stmt_node *n = snode_new(STMT_DIRECTIVE);
    n->dir_str = dir;
    n->id = id;
    return n;
}

stmt_node *stmt_func(int func_id, stmt_node *body) {
    stmt_node *n = snode_new(STMT_FUNC);
    n->id = func_id;
    n->body = body;
    return n;
}

// ----------------------------------------------------------------------------
// statement walker -----------------------------------------------------------
// ----------------------------------------------------------------------------

// ----------------------------------------------------------------------------
// Dirac statements -----------------------------------------------------------
// ----------------------------------------------------------------------------
// The expression is checked for shape and for its target, then computed in
// loops by dirac.c (docs/design/dirac-expressions.md, step b).

static int is_prod(const expr_node *n) {
    return n && n->kind == EXPR_DIRAC_PROD;
}

// the target array dst against the shape of the expression
static void dirac_check_target(int dst, expr_node *r, int line) {
    char *name = strip_fn_prefix(v_table[dst].name);
    if (v_table[dst].type == TY_NONE) {
        fatal(MSG_ERR_DECL_FIRST, line, name);
    }

    int rows = 1, cols = 1, fits;
    if (v_table[dst].dims == AR_1D) {
        rows = v_table[dst].size;
        fits =
            (dim_fits(r->rows, rows) && r->cols == 1) || (r->rows == 1 && dim_fits(r->cols, rows));
    } else if (v_table[dst].dims == AR_2D) {
        rows = v_table[dst].size;
        cols = v_table[dst].cols;
        fits = dim_fits(r->rows, rows) && dim_fits(r->cols, cols);
    } else {
        fits = 0;
    }

    if (!fits) {
        char b1[64], b2[64];
        fatal(MSG_ERR_DIRAC_TARGET_SHAPE, line, name, shape_text(rows, cols, b1, sizeof b1),
              shape_text(r->rows, r->cols, b2, sizeof b2));
    }
}

// -c|a⟩ parses as -(c|a⟩), the minus looser than the product; the old rule
// read it as (-c)|a⟩. Moving the minus onto the number gives the forms below
// c|a⟩ with -c as the number, and the assembly of before.
static expr_node *dirac_fold_neg(expr_node *n) {
    if (!n) {
        return n;
    }
    n->left = dirac_fold_neg(n->left);
    n->right = dirac_fold_neg(n->right);
    if (n->kind == EXPR_UNOP && n->op == OP_NEG && is_prod(n->left) && is_number(n->left->left)) {
        expr_node *p = n->left;
        p->left = expr_unop(OP_NEG, p->left);
        shapecheck_expr(p->left);
        typecheck_expr(p->left);
        return p;
    }
    return n;
}

static void dirac_emit(int dst, expr_node *r, int line) {
    shapecheck_expr(r);
    typecheck_expr(r);
    r = dirac_fold_neg(r);
    dirac_check_target(dst, r, line);
    // a # |in(p)⟩, a whole int array from a port: the burst in (#260), as
    // in(p, a); a float or comp array still takes its words one by one
    if (r->kind == EXPR_DIRAC_IN && v_table[dst].type == TY_INT) {
        builtin_in_array(r->id, dst);
        return;
    }
    dirac_loops(dst, r, line);
}

// out(p, X) / fout(p, X): a number as before; a vector, an element a word
static void dirac_out(stmt_node *n) {
    expr_node *r = n->rhs;
    // out(p, a), a whole array named alone: the burst out (#242)
    if (r->kind == EXPR_VAR && v_table[r->id].dims > AR_NONE) {
        builtin_out_array(n->id, r->id, n->op);
        return;
    }
    shapecheck_expr(r);

    if (!is_number(r)) {
        typecheck_expr(r);
        r = dirac_fold_neg(r);
    }
    if (is_number(r)) {
        if (n->op) {
            builtin_fout(n->id, ast_emit_expr(r));
        } else {
            builtin_out(n->id, ast_emit_expr(r));
        }
        return;
    }
    if (r->rows != 1 && r->cols != 1) {
        char b[64];
        fatal(MSG_ERR_DIRAC_OUT_MATRIX, n->line, shape_text(r->rows, r->cols, b, sizeof b));
    }
    typecheck_expr(r);
    dirac_loops_out(n->id, r, n->op, n->line);
}

// the condition of an if, while or do, for a JIZ to its false side: an int
// a != b becomes a ^ b, zero exactly when the two are equal, one XOR where
// a != b as a value is EQU; LIN (two literals still fold as a whole)
static expr cond_expr(expr_node *c) {
    if (c->kind == EXPR_BINOP && c->op == OP_NE &&
        !(c->left->kind == EXPR_LITERAL && c->right->kind == EXPR_LITERAL)) {
        typecheck_expr(c);
        if (c->left->type == TY_INT && c->right->type == TY_INT) {
            expr a = ast_emit_expr(c->left);
            expr b = ast_emit_expr(c->right);
            return oper_bitw(a, b, 2);
        }
    }
    return ast_emit_expr(c);
}

// a condition or a switch index into the acc as an int word, for the
// STMT_IF / STMT_WHILE / STMT_SWITCH walker cases. A condition (is_switch 0)
// is true when it is not zero: a float is tested by its mantissa (AND
// 2^NBMANT - 1, no conversion) and a comp by its two parts, with no warning.
// A switch index (is_switch 1) is converted to int, truncating, with the
// MSG_WARN_CASE_FLOAT or MSG_WARN_CASE_COMP warning
static void emit_cond_int_load(expr e, int is_switch) {
    const char *msg_float = MSG_WARN_CASE_FLOAT; // a switch index still converts (truncates)
    const char *msg_comp = MSG_WARN_CASE_COMP;

    if ((e.type == TY_INT) && (e.id != 0)) {
        add_instr("LOD %s\n", v_table[e.id].name);
    }
    // int acc: nothing

    // An if/while/for/do condition tests a float by its mantissa: a SAPHO
    // float is zero exactly when its mantissa is (the leading one is kept),
    // so C's "true when not zero" is AND 2^NBMANT - 1 (Scripts/fcond). A switch
    // index still converts (F2I, truncating).
    long long mask = mant_pow2() - 1;
    if ((e.type == TY_FLOAT) && (e.id != 0)) {
        if (is_switch) {
            warn(msg_float, pctx.line_num + 1);
            add_instr("F2I_M %s\n", v_table[e.id].name);
        } else {
            add_instr("LOD %s\n", v_table[e.id].name);
            add_instr("AND %lld\n", mask);
        }
    }
    if ((e.type == TY_FLOAT) && (e.id == 0)) {
        if (is_switch) {
            warn(msg_float, pctx.line_num + 1);
            add_instr("F2I\n");
        } else {
            add_instr("AND %lld\n", mask);
        }
    }
    // a comp condition is true when its real or its imaginary part is not
    // zero (C99): (re OR im) AND mask, the mask being the same for both
    if (e.type == TY_CCONST) {
        expr etr, eti;
        get_cmp_cst(e, &etr, &eti);
        if (is_switch) {
            warn(msg_comp, pctx.line_num + 1);
            add_instr("F2I_M %s\n", v_table[etr.id].name);
        } else {
            add_instr("LOD %s\n", v_table[etr.id].name);
            add_instr("ORR %s\n", v_table[eti.id].name);
            add_instr("AND %lld\n", mask);
        }
    }
    if ((e.type == TY_COMP) && (e.id != 0)) {
        if (is_switch) {
            warn(msg_comp, pctx.line_num + 1);
            add_instr("F2I_M %s\n", v_table[e.id].name);
        } else {
            add_instr("LOD %s\n", v_table[e.id].name);
            add_instr("ORR %s\n", sym(get_img_id(e.id))->name);
            add_instr("AND %lld\n", mask);
        }
    }
    if ((e.type == TY_COMP) && (e.id == 0)) { // the imag part in the acc, the real on the stack
        if (is_switch) {
            warn(msg_comp, pctx.line_num + 1);
            add_instr("POP\n");
            add_instr("F2I\n");
        } else {
            add_instr("S_ORR\n");
            add_instr("AND %lld\n", mask);
        }
    }
}

// ----------------------------------------------------------------------------
// can a function reach its end? ---------------------------------------------
// ----------------------------------------------------------------------------
// A function that is not void and whose end some path reaches would run on
// into the code of the next function. falls_through(n): can control leave n
// at its end (not by a return)? It answers yes when it cannot tell, so the
// error is never missed; a path the code cannot take (a condition always
// false) still counts.

// a break of loop or switch `id` (kind STMT_BREAK_WHILE or STMT_SWITCH_BREAK)
// somewhere inside n
static int has_break(const stmt_node *n, stmt_kind kind, int id) {
    if (!n) {
        return 0;
    }
    if (n->kind == kind && n->id == id) {
        return 1;
    }
    for (int i = 0; i < n->kids_n; i++) {
        if (has_break(n->kids[i], kind, id)) {
            return 1;
        }
    }
    return has_break(n->then_body, kind, id) || has_break(n->else_body, kind, id) ||
           has_break(n->body, kind, id);
}

static int falls_through(const stmt_node *n) {
    if (!n) {
        return 1;
    }
    switch (n->kind) {
    case STMT_RETURN:
        return 0;
    case STMT_BREAK_WHILE:
    case STMT_SWITCH_BREAK:
    case STMT_CONTINUE:
        return 0; // it leaves, but not at its end: the loop or switch counts it
    case STMT_BLOCK:
        for (int i = 0; i < n->kids_n; i++) {
            if (!falls_through(n->kids[i])) {
                return 0;
            }
        }
        return 1;
    case STMT_IF: // with no else, the false side goes on
        return !n->else_body || falls_through(n->then_body) || falls_through(n->else_body);
    case STMT_WHILE:
    case STMT_DO: // while (1) leaves only by a break
        return !is_const_true(n->cond) || has_break(n->body, STMT_BREAK_WHILE, n->id);
    case STMT_SWITCH: { // falling from case to case, every entry runs to the
        int def = 0;    // end of the body: with a default and no break, the
        for (int i = 0; n->body && i < n->body->kids_n; i++) { // body's last statement decides
            if (n->body->kids[i]->kind == STMT_DEFAULT_LABEL) {
                def = 1;
            }
        }
        if (!def || has_break(n->body, STMT_SWITCH_BREAK, n->id)) {
            return 1;
        }
        for (int i = n->body->kids_n - 1; i >= 0; i--) {
            stmt_kind k = n->body->kids[i]->kind;
            if (k != STMT_CASE_LABEL && k != STMT_DEFAULT_LABEL) {
                return falls_through(n->body->kids[i]);
            }
        }
        return 1;
    }
    default:
        return 1;
    }
}

static stmt_node *stmt_prev; // set by STMT_BLOCK for the kid it emits next

void stmt_emit(stmt_node *n) {
    // Idempotent guard: once a node has been emitted, subsequent walker
    // calls on it are no-ops. Useful when an outer block walker reaches
    // a kid that has already been emitted by a prior pass.
    if (!n || n->emitted) {
        return;
    }

    // Save/restore emit_line so nested ast_emit_expr / stmt_emit calls (which
    // overwrite emit_line for their own sub-emissions) leave the statement's
    // line in place for any direct add_instr / helper call that fires after
    // the sub-walks return. Pre-AST, line_num was the lexer's current line
    // at every grammar action, so f_lin entries automatically tracked source
    // location. Post-AST the walker fires after parsing finishes, so we have
    // to set emit_line explicitly from n->line here.
    int saved_emit_line = ectx.emit_line;
    ectx.emit_line = n->line;
    int saved_line_num = pctx.line_num; // keep warning / MSG_INFO line in sync (see ast_emit_expr)
    pctx.line_num = n->line - 1;

    // the statement emitted right before this one in the same block, nothing
    // between (a while uses it as its for-init: see for_bottom_test); a
    // statement reached any other way has none
    stmt_node *prev = stmt_prev;
    stmt_prev = NULL;

    switch (n->kind) {
    case STMT_ASSIGN:
        // x = cade(k); / x = fcade(k); as the whole right-hand side: the
        // partner's word goes into x as it is, with x's type (no convert)
        if (n->rhs && n->rhs->kind == EXPR_STDLIB_CALL &&
            (n->rhs->op == OP_STD_CADE || n->rhs->op == OP_STD_FCADE)) {
            assign_set(n->id, builtin_cade(n->id, n->rhs->id));
        } else {
            assign_set(n->id, ast_emit_expr(n->rhs));
        }
        break;

    case STMT_PPLUS:
        if (!n->idx) {
            assign_pplus(n->id, n->op & STEP_DEC);
        } else if (!n->idx2) {
            assign_aplus(n->id, ast_emit_expr(n->idx), n->op & STEP_DEC);
        } else {
            // one statement each: C leaves the order of a call's
            // arguments to the host compiler, and the first index must
            // be emitted first (it goes to the stack, the second to the acc)
            expr i1 = ast_emit_expr(n->idx);
            expr i2 = ast_emit_expr(n->idx2);
            assign_apl2d(n->id, i1, i2, n->op & STEP_DEC);
        }
        break;

    case STMT_ARRAY_ASSIGN:
        // Constant 1D forward index with an RHS of the array's own type
        // (int, float, or comp var/literal/acc into a comp array): store
        // directly with SET_V (the assembler bakes the offset into a plain
        // SET to arr_base+k), skipping the index materialise + stack push
        // + indirect STI. Every other shape (2D, reversed array, an RHS
        // that needs a conversion) falls through to the indirect path.
        if (!n->idx2 && n->op == 0 && n->idx->kind == EXPR_LITERAL &&
            v_table[n->id].type >= TY_INT && v_table[n->id].type <= TY_COMP) {
            int at = v_table[n->id].type;
            typecheck_expr(n->idx);
            typecheck_expr(n->rhs);
            int rt = n->rhs->type;
            if (n->idx->type == TY_INT && (rt == at || (at == TY_COMP && rt == TY_CCONST))) {
                int k = lit_int(v_table[n->idx->id].name);
                assign_array_const(n->id, k, AR_1D, ast_emit_expr(n->rhs));
                break;
            }
        }
        // two constant indexes of a matrix: one constant offset, row by row
        if (n->idx2 && n->idx->kind == EXPR_LITERAL && n->idx2->kind == EXPR_LITERAL &&
            v_table[n->id].dims == AR_2D && v_table[n->id].type >= TY_INT &&
            v_table[n->id].type <= TY_COMP) {
            int at = v_table[n->id].type;
            typecheck_expr(n->idx);
            typecheck_expr(n->idx2);
            typecheck_expr(n->rhs);
            int rt = n->rhs->type;
            if (n->idx->type == TY_INT && n->idx2->type == TY_INT &&
                (rt == at || (at == TY_COMP && rt == TY_CCONST))) {
                int r = lit_int(v_table[n->idx->id].name), c = lit_int(v_table[n->idx2->id].name);
                const_index_check(n->id, r, v_table[n->id].size);
                const_index_check(n->id, c, v_table[n->id].cols);
                assign_array_const(n->id, r * v_table[n->id].cols + c, AR_2D,
                                   ast_emit_expr(n->rhs));
                break;
            }
        }
        // First emit the index calculation (leaves it in acc),
        // then the walker on the RHS pushes that, computes the value,
        // and assign_array emits the indexed-store.
        if (n->idx2) {
            typecheck_expr(n->idx);
            typecheck_expr(n->idx2);
            // a computed column: row * row length + column as one int
            // expression, as in EXPR_ARRAY_INDEX
            if (!is_expr_leaf(n->idx2) && v_table[n->id].dims == AR_2D && n->idx->type == TY_INT &&
                n->idx2->type == TY_INT) {
                char b[16];
                snprintf(b, sizeof b, "%d", v_table[n->id].cols);
                expr_node *s = expr_lit(TY_INT, lex_inum(b));
                expr_node *m = expr_binop(OP_MUL, n->idx, s);
                expr_node *a = expr_binop(OP_ADD, m, n->idx2);
                expr e = ast_emit_expr(a);
                v_table[n->id].dims = AR_1D;
                arr_1d_index(n->id, e);
                v_table[n->id].dims = AR_2D;
                char *key;
                if (idx_key(a, &key)) {
                    acc_now(key);
                }
                free(key);
                free(a);
                free(m);
                free(s);
            } else {
                expr i1 = ast_emit_expr(n->idx); // first, as in EXPR_ARRAY_INDEX
                expr i2 = ast_emit_expr(n->idx2);
                arr_2d_index(n->id, i1, i2);
            }
        } else {
            arr_1d_index(n->id, ast_emit_expr(n->idx));
            char *key;
            if (idx_key(n->idx, &key)) {
                acc_now(key);
            }
            free(key);
        }
        // an int variable as the whole index, which the right-hand side
        // cannot change: assign_array may read it again for a second word
        ectx.assign_idx_reload =
            (!n->idx2 && n->idx->kind == EXPR_VAR && v_table[n->idx->id].type == TY_INT &&
             !v_table[n->idx->id].dims && rhs_keeps(n->rhs))
                ? n->idx->id
                : 0;
        assign_array(n->id, ast_emit_expr(n->rhs), n->op);
        ectx.assign_idx_reload = 0;
        // the store leaves the element in the acc: a read of it right
        // after takes the acc, when the right-hand side changed no index
        {
            char *key = NULL;
            if (n->op == 0 && rhs_keeps(n->rhs) && elem_key(n->id, n->idx, n->idx2, &key)) {
                acc_holds_elem(key);
            }
            free(key);
        }
        break;

    case STMT_RETURN:
        if (n->rhs) {
            declare_ret(ast_emit_expr(n->rhs), 1);
        } else {
            void_ret();
        }
        break;

    case STMT_OUT:
        dirac_out(n);
        break;

    case STMT_TOMA:
        // toma(k, a), a whole array named alone: the link burst (#262)
        if (n->rhs->kind == EXPR_VAR && v_table[n->rhs->id].dims > AR_NONE) {
            builtin_toma_array(n->id, n->rhs->id);
            break;
        }
        builtin_toma(ast_emit_expr(n->rhs), n->id);
        break;

    case STMT_CADE_ARRAY:
        builtin_cade_array(n->id, n->id2);
        break;

    case STMT_COPY:
        builtin_copy(ast_emit_expr(n->rhs), n->id);
        break;

    case STMT_IN_ARRAY:
        builtin_in_array(n->id, n->id2);
        break;

    case STMT_DIRAC:
        dirac_emit(n->id, n->rhs, n->line);
        break;

    case STMT_DIRAC_SHIFT:
        // a value computed in the acc that reads no element of the vector
        // and writes no variable: the vector shifts first and the value
        // goes straight into a[0], instead of waiting in __aux_var
        typecheck_expr(n->rhs);
        if (n->id == n->id2 && !is_expr_leaf(n->rhs) && rhs_keeps(n->rhs) &&
            !expr_reads(n->rhs, n->id) && (n->rhs->type == TY_INT || n->rhs->type == TY_FLOAT) &&
            v_table[n->id].dims == AR_1D &&
            (v_table[n->id].type == TY_INT || v_table[n->id].type == TY_FLOAT)) {
            builtin_shift(n->id, expr_make(n->rhs->type, 0), n->id2, 1);
            builtin_shift_in(n->id, ast_emit_expr(n->rhs));
        } else {
            builtin_shift(n->id, ast_emit_expr(n->rhs), n->id2, 0);
        }
        break;

    case STMT_VOID_CALL:
        ast_emit_expr(n->rhs); // walks the EXPR_FUNC_CALL: par_check + CAL
        // a comp function returns its real part on the stack: a call
        // whose value nobody uses drops it
        if (v_table[n->rhs->id].type == TY_FCOMP) {
            add_instr("POP\n");
        }
        break;

    case STMT_DIRE_INTER:
        directive_inter();
        break;

    case STMT_DIRE_TOAQUI:
        directive_toaqui();
        break;

    case STMT_BLOCK:
        for (int i = 0; i < n->kids_n; i++) {
            stmt_prev = i ? n->kids[i - 1] : NULL;
            stmt_emit(n->kids[i]);
        }
        break;

    case STMT_IF: {
        // if (a == b) break;  /  if (a != b) continue;  ... : a body that is
        // only a jump, under an int == or !=, becomes one JIZ straight to
        // the jump's target: acc = a ^ b is zero exactly when a == b, and
        // acc = (a == b) is zero exactly when a != b. Saves the JMP (and
        // the != inversion) of the general form below.
        char jt[48];
        if (!n->else_body && jump_only_target(n->then_body, jt, sizeof jt) &&
            n->cond->kind == EXPR_BINOP && (n->cond->op == OP_EQ || n->cond->op == OP_NE)) {
            typecheck_expr(n->cond);
            if (n->cond->left->type == TY_INT && n->cond->right->type == TY_INT) {
                expr a = ast_emit_expr(n->cond->left);
                expr b = ast_emit_expr(n->cond->right);
                emit_cond_int_load(n->cond->op == OP_EQ ? oper_bitw(a, b, 2) : oper_cmp(a, b, 2),
                                   0);
                add_instr("JIZ %s\n", jt);
                acc_live = 0;
                break;
            }
        }
        emit_cond_int_load(cond_expr(n->cond), 0);
        add_instr("JIZ __Lif%delse\n", n->id);
        acc_live = 0;

        stmt_emit(n->then_body);

        if (n->else_body) {
            add_instr("JMP __Lif%dend\n", n->id);
            add_sinst(0, "@__Lif%delse ", n->id);
            stmt_emit(n->else_body);
            add_sinst(0, "@__Lif%dend ", n->id);
        } else {
            add_sinst(0, "@__Lif%delse ", n->id);
        }
        break;
    }

    case STMT_WHILE: {
        arrlife_loop_begin(n); // the words a for's body touches (arrlife.c, #236)
        // a while right after `k = c0;` in its block, with no step: the
        // same bottom test as a for. Its continue jumps to Lwh<n> (the
        // loop's top for a while), so Lwh<n> goes right before the test,
        // only when a continue needs it (a label clears the acc peephole,
        // which drops the test's LOD k after the body's SET k), and the
        // body starts at Lwh<n>top
        expr_node *wt = !n->then_body && !n->else_body ? for_bottom_test(n, prev) : NULL;
        if (wt) {
            add_sinst(0, "@__Lwh%dtop ", n->id);
            acc_live = 0;
            stmt_emit(n->body);
            if (has_break(n->body, STMT_CONTINUE, n->id)) {
                add_sinst(0, "@__Lwh%d ", n->id);
            }
            emit_cond_int_load(ast_emit_expr(wt), 0);
            add_instr("JIZ __Lwh%dtop\n", n->id); // condition holds -> next turn
            add_sinst(0, "@__Lwh%dend ", n->id);
            acc_live = 0;
            expr_free(wt);
            arrlife_loop_end(n);
            break;
        }
        expr_node *bt =
            n->else_body ? for_bottom_test(n, n->then_body ? n->then_body : prev) : NULL;
        if (bt) { // for (k = c0; k < c1; ...): see for_bottom_test
            add_sinst(0, "@__Lwh%d ", n->id);
            acc_live = 0;
            stmt_emit(n->body);
            if (n->op) {
                add_sinst(0, "@__Lwh%dcont ", n->id);
            }
            stmt_emit(n->else_body);
            emit_cond_int_load(ast_emit_expr(bt), 0);
            add_instr("JIZ __Lwh%d\n", n->id); // condition holds -> next turn
            add_sinst(0, "@__Lwh%dend ", n->id);
            acc_live = 0;
            expr_free(bt);
            arrlife_loop_end(n);
            break;
        }
        add_sinst(0, "@__Lwh%d ", n->id);
        if (!is_const_true(n->cond)) { // while (1): nothing to test
            emit_cond_int_load(cond_expr(n->cond), 0);
            add_instr("JIZ __Lwh%dend\n", n->id);
        }
        acc_live = 0;

        stmt_emit(n->body);

        // For a `for`, the step lives in else_body and is emitted here, after
        // the body and before the back-edge -- this is where `continue`
        // lands so the step still runs. The Lwh<n>cont label is only emitted
        // when a continue actually targets this loop (op set by
        // exec_continue), so loops without continue stay byte-identical.
        if (n->op) {
            add_sinst(0, "@__Lwh%dcont ", n->id);
        }
        if (n->else_body) {
            stmt_emit(n->else_body);
        }

        add_instr("JMP __Lwh%d\n", n->id);
        add_sinst(0, "@__Lwh%dend ", n->id);
        arrlife_loop_end(n);
        break;
    }

    case STMT_DO: {
        // do { body } while (cond); -- body runs first, condition tested at
        // the bottom, so the body always runs at least once. Shares the
        // Lwh<n> label namespace, so break (-> Lwh<n>end) and continue (->
        // Lwh<n>cont) ride the same stacks as while/for. continue lands at
        // Lwh<n>cont, just before the test, so it re-evaluates the condition.
        add_sinst(0, "@__Lwh%d ", n->id);
        acc_live = 0;

        stmt_emit(n->body);

        if (n->op) {
            add_sinst(0, "@__Lwh%dcont ", n->id); // continue target
        }
        if (!is_const_true(n->cond)) { // while (1): no test
            emit_cond_int_load(cond_expr(n->cond), 0);
            add_instr("JIZ __Lwh%dend\n", n->id); // condition false -> exit
        }
        add_instr("JMP __Lwh%d\n", n->id); // condition true  -> loop
        add_sinst(0, "@__Lwh%dend ", n->id);
        acc_live = 0;
        break;
    }

    case STMT_SWITCH: {
        expr cond_e = ast_emit_expr(n->cond);

        // An int switch with int cases dispatches on differences, with the
        // value kept in the acc (JIZ leaves it there): acc = s - v1 is zero
        // exactly for case v1, then adding v1 - v2 makes it s - v2, and so
        // on -- `ADD d; JIZ body` per case, no copy of s in memory. Word
        // arithmetic wraps at NUBITS, so the differences are taken modulo
        // 2^NUBITS too and every compare stays exact.
        // emit_cond_int_load leaves an int whatever the index's type (a
        // float or the real part of a comp, truncated), so int cases
        // take this path for any index
        int int_cases = 1;
        for (int i = 0; int_cases && n->body && i < n->body->kids_n; i++) {
            if (n->body->kids[i]->kind == STMT_CASE_LABEL && n->body->kids[i]->id4 != TY_INT) {
                int_cases = 0;
            }
        }
        if (int_cases) {
            emit_cond_int_load(cond_e, 1);
            long long last_v = 0;
            int def_idx = -1;
            stmt_node *body = n->body;
            for (int i = 0; body && i < body->kids_n; i++) {
                stmt_node *kid = body->kids[i];
                if (kid->kind == STMT_CASE_LABEL) {
                    long long v = lit_val(v_table[kid->id3].name);
                    long long d = to_word((long long)((unsigned long long)last_v -
                                                      (unsigned long long)v)); // acc += d
                    if (d) {
                        add_instr("ADD %lld\n", d);
                    }
                    add_instr("JIZ __sw_body_%d_%d\n", n->id, kid->id2);
                    last_v = v;
                } else if (kid->kind == STMT_DEFAULT_LABEL) {
                    def_idx = kid->id2;
                }
            }
            if (def_idx >= 0) {
                add_instr("JMP __sw_body_%d_%d\n", n->id, def_idx);
            } else {
                add_instr("JMP __switch_end_%d\n", n->id);
            }
            acc_live = 0;
            for (int i = 0; body && i < body->kids_n; i++) {
                stmt_node *kid = body->kids[i];
                if (kid->kind == STMT_CASE_LABEL || kid->kind == STMT_DEFAULT_LABEL) {
                    add_sinst(0, "@__sw_body_%d_%d ", n->id, kid->id2);
                    acc_live = 0;
                } else {
                    stmt_emit(kid);
                }
            }
            add_sinst(0, "@__switch_end_%d ", n->id);
            acc_live = 0;
            break;
        }

        // General dispatch (a float case): the implicit `switch_exp` var
        // holds the index as emit_cond_int_load leaves it, an int, and the
        // dispatch block below compares each case value with it (a float
        // case converts the int: case 2.0 matches 2, case 1.5 nothing).
        if (find_var("__switch_exp") == -1) {
            add_var("__switch_exp");
        }
        int sw_id = find_var("__switch_exp");
        v_table[sw_id].type = TY_INT;
        v_table[sw_id].used = 0;

        emit_cond_int_load(cond_e, 1);
        add_instr("SET __switch_exp\n");
        acc_live = 0;

        // The body is a flat block of CASE_LABEL / DEFAULT_LABEL markers and
        // statements in source order. We emit it in two passes so the case
        // bodies sit contiguously and a case without `break` falls through
        // to the next -- real C semantics (the old single-pass scheme
        // re-tested switch_exp at every label, which skipped instead of
        // falling through).
        stmt_node *body = n->body;
        int def_idx = -1; // case-index of the default label, if present

        // Pass 1 -- dispatch: compare switch_exp against each case value and
        // jump to that case's body when equal. With JIZ only, "jump if
        // equal" is `JIZ <skip>` (taken when NOT equal) + `JMP <body>`.
        for (int i = 0; body && i < body->kids_n; i++) {
            stmt_node *kid = body->kids[i];
            if (kid->kind == STMT_CASE_LABEL) {
                expr e1 = num2exp(kid->id3, kid->id4);
                expr e2 = id2exp(sw_id);
                oper_cmp(e1, e2, 2);                                 // acc = (val == switch_exp)
                add_instr("JIZ __sw_disp_%d_%d\n", n->id, kid->id2); // not equal -> next entry
                add_instr("JMP __sw_body_%d_%d\n", n->id, kid->id2); // equal     -> this body
                add_sinst(0, "@__sw_disp_%d_%d ", n->id, kid->id2);
                acc_live = 0;
            } else if (kid->kind == STMT_DEFAULT_LABEL) {
                def_idx = kid->id2;
            }
        }
        // nothing matched -> default body (if any), else the switch end.
        if (def_idx >= 0) {
            add_instr("JMP __sw_body_%d_%d\n", n->id, def_idx);
        } else {
            add_instr("JMP __switch_end_%d\n", n->id);
        }
        acc_live = 0;

        // Pass 2 -- bodies, contiguous. A label node only drops its body
        // label; everything else emits in order (statements, breaks, nested
        // switches). No compare here, so control falls from one body into
        // the next exactly like C.
        for (int i = 0; body && i < body->kids_n; i++) {
            stmt_node *kid = body->kids[i];
            if (kid->kind == STMT_CASE_LABEL || kid->kind == STMT_DEFAULT_LABEL) {
                add_sinst(0, "@__sw_body_%d_%d ", n->id, kid->id2);
                acc_live = 0;
            } else {
                stmt_emit(kid);
            }
        }
        add_sinst(0, "@__switch_end_%d ", n->id);
        acc_live = 0;
        break;
    }

    // CASE_LABEL / DEFAULT_LABEL are consumed directly by the enclosing
    // STMT_SWITCH two-pass walk above; they never emit on their own.
    case STMT_CASE_LABEL:
    case STMT_DEFAULT_LABEL:
        break;

    case STMT_SWITCH_BREAK:
        add_instr("JMP __switch_end_%d\n", n->id);
        break;

    case STMT_CONTINUE:
        // for: jump to the step label (Lwh<n>cont) so the step runs before
        // the next condition test; while: jump to Lwh<n>, its top, or its
        // test when it tests at the bottom (STMT_WHILE).
        if (n->op) {
            add_instr("JMP __Lwh%dcont\n", n->id);
        } else {
            add_instr("JMP __Lwh%d\n", n->id);
        }
        break;

    case STMT_BREAK_WHILE:
        add_instr("JMP __Lwh%dend\n", n->id);
        break;

    case STMT_DECLAR_ARR_1D:
        declare_arr_1d_emit(n->id, n->id2, n->id3);
        break;

    case STMT_DECLAR_ARR_2D:
        declare_arr_2d_emit(n->id, n->id2, n->id3, n->id4);
        break;

    case STMT_DECLAR_DIRAC:
        // base array #array directive(s), then the Dirac expression
        declare_arr_1d_emit(n->id, n->id2, -1);
        dirac_emit(n->id, n->rhs, n->line);
        break;

    case STMT_FUNC_HEADER: {
        // Function prologue (main comes first in the program, prog_emit,
        // so no JMP main is needed to reach it). Emits, in order:
        //   - @<funcname>            (label)
        //   - SET_P <p[k]>           (last-to-second param, with imag
        //                             half first when the param is comp)
        //   - SET   <p[0]>           (first param)
        add_sinst(0, "@%s ", v_table[n->id].name);
        for (int i = n->n_params - 1; i >= 1; i--) {
            int pid = n->params[i];
            if (v_table[pid].type > TY_FLOAT) {
                add_instr("SET_P %s\n", sym(get_img_id(pid))->name);
            }
            add_instr("SET_P %s\n", v_table[pid].name);
        }
        if (n->n_params >= 1) {
            int pid = n->params[0];
            if (v_table[pid].type > TY_FLOAT) {
                add_instr("SET_P %s\n", sym(get_img_id(pid))->name);
            }
            add_instr("SET %s\n", v_table[pid].name);
        }
        // No reset here: the label is above the parameter SETs, so the body
        // is reached only by falling through them, and the first
        // parameter is still in the acc (the peephole drops a LOD of it).
        break;
    }

    case STMT_DIRECTIVE:
        // Pre-function configuration line. Goes straight into the asm
        // header (no instruction slot, no f_lin entry).
        add_sinst(0, "%s %s\n", n->dir_str, v_table[n->id].name);
        break;

    case STMT_FUNC: {
        // Full function definition. Resets ret_ok (set by STMT_RETURN
        // walker when a `return` statement fires) and stashes the
        // current function id into pctx.fun_parse so declare_ret
        // - reached at walker time from STMT_RETURN - can validate the
        // return type against the enclosing function. Then walks the
        // body, validates that a non-void function actually emitted a
        // return somewhere, and finally emits the trailing exit
        // instruction (@fim JMP fim for main, RET for void).
        // Non-void/non-main functions rely on the explicit `return
        // exp;` inside the body to emit their own RET.
        int saved_fun_parse = pctx.fun_parse;
        pctx.fun_parse = n->id;
        // emit_fname carries this function's name through the body walk so
        // strip_fn_prefix() can strip the "<fn>_" prefix from diagnostics. It is
        // DISPLAY-ONLY: lex_id() still keys off the (empty-during-walk)
        // pctx.fname, so the temp-variable names -- and the assembly -- are
        // unchanged. Globals (no prefix) are unaffected by strip_fn_prefix.
        const char *saved_emit_fname = ectx.emit_fname;
        ectx.emit_fname = v_table[n->id].name;
        int saved_emit_fid = ectx.emit_fid; // the caller of every CAL in the body
        ectx.emit_fid = n->id;
        pctx.ret_ok = 0;
        stmt_emit(n->body);
        ectx.emit_fid = saved_emit_fid;
        ectx.emit_fname = saved_emit_fname;
        pctx.fun_parse = saved_fun_parse;

        // not void: no path may reach the end (the next function's code)
        if ((v_table[n->id].type != TY_FVOID) && (pctx.ret_ok == 0 || falls_through(n->body))) {
            fatal(MSG_ERR_FUNC_NO_RETURN, v_table[n->id].name);
        }

        if (strcmp(v_table[n->id].name, "main") == 0) {
            add_sinst(-3, "@fim JMP fim\n");
            link_sync_emit(); // #LKSYNC k for the links used with a _sync form
            v_table[n->id].used = 1;
        } else if (v_table[n->id].type == TY_FVOID) {
            add_instr("RET\n");
        }
        break;
    }
    }

    n->emitted = 1;
    ectx.emit_line = saved_emit_line;
    pctx.line_num = saved_line_num;
}

void stmt_free(stmt_node *n) {
    if (!n) {
        return;
    }
    expr_free(n->rhs);
    expr_free(n->idx);
    expr_free(n->idx2);
    expr_free(n->cond);
    if (n->kind != STMT_WHILE) {
        stmt_free(n->then_body); // a while's is only a reference to its for-init
    }
    stmt_free(n->else_body);
    stmt_free(n->body);
    for (int i = 0; i < n->kids_n; i++) {
        stmt_free(n->kids[i]);
    }
    free(n->kids);
    free(n->params);
    free(n);
}

// Appends a stmt_node to the currently-open STMT_BLOCK. The stack always
// has at least the global stmt_list opened by parse_init, so the top is
// never empty - every reduce that builds a statement just parks the node
// here and lets the walker (driven by `fim : prog` -> prog_emit, or by
// an enclosing if_fim / while_stmt / end_switch closer) emit it later.
void stmt_append(stmt_node *n) {
    stmt_block_push(stmt_list_stack[stmt_list_stack_n - 1], n);
}
