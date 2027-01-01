// ----------------------------------------------------------------------------
// the life of arrays and the area the temporary ones share (#234, #236) ------
// ----------------------------------------------------------------------------
// A temporary array is a local of a function other than main with neither
// static nor const (arr_temp): it lives only during the call. The walker
// hands each one to ovl_add instead of writing its #array, every line it
// writes to ovl_note, and the two ends of every loop to arrlife_loop_begin
// and arrlife_loop_end. Once the walk is over, ovl_finish:
//
//   1. builds the flow of the program from the lines: the next line, the
//      jumps, the calls (a call is a summary of its callee, never an edge
//      into it), the RETs, and the #PRACA restart point, which any line can
//      reach (the itr pulse empties both stacks and runs from there);
//   2. works out, word by word, where each array is in use: a word is in
//      use just before a line when a write of it can reach the line and a
//      read of it can follow, with no full rewrite in between. A global is
//      followed across the calls, the returns and main's loop; its words
//      hold a value from the start (zero, or their initial values). A
//      temporary array's words start unwritten at each call and are dead
//      after its return;
//   3. gives each temporary array, the largest first, words that nothing
//      else needs while it is in use: inside a global array that is not in
//      use then (its #arrayo names the global), or in __ovl, a new area.
//
// A function's return value tied to its caller's test (#236, step C): a RET
// right after `LOD c`, with no jump landing on it, returns the constant c;
// a call followed only by `SET v` (and `LOD v`) and then a JIZ or JNZ, with
// no label in between, tests exactly that value, since the acc holds it. So
// what is needed after a RET of 0 is what the caller's zero branch needs,
// and after a RET of anything else what its other branch needs (the `ok =
// calcula(); if (ok) ...` of a status function).
//
// Two arrays clash when one is in use where the other is, or where the other
// is written. A temporary array in use across a call clashes with every
// temporary array of the callee and of the functions it calls (live_at), and
// with the words of a global the callee may write.
//
// What the loops add (arrlife_loop_begin): in `for (k = 0; k < N; k++)` whose
// body leaves only at its end (no break, continue or return) and does not
// change k, k runs over 0 .. N-1. So an array the body indexes only by k is
// touched only there; a store `a[k] = e;` at the top of the body, with no
// read of a in the body, rewrites words 0 .. N-1 of a before the loop is over
// (the values a held before are dead on entry); and `l[k] = e;` after the
// body read g only as g[k] writes each word of l over the word of g the loop
// has just read for the last time, so l may live inside g while the loop runs
// if g's words 0 .. N-1 are not needed after it; the mirror case, `g[k] = e;`
// after the body's last read of l[k], lets l live inside g if l's words
// 0 .. N-1 are not needed after the loop. A function the body calls must
// not touch g. Everything else is taken as touching any word.

// global includes
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

// local includes
#include "../Headers/arrlife.h"
#include "../Headers/data_declar.h"
#include "../Headers/convert.h"
#include "../Headers/global.h"
#include "../Headers/symbols.h"
#include "../Headers/messages.h"
#include "../Headers/diag.h"
#include "../../common/xstr.h"
#include "../../common/asm_share.h"

typedef unsigned long long u64;

#define GROW(a, n, c)                                                                              \
    do {                                                                                           \
        if ((n) >= (c)) {                                                                          \
            (c) = (c) ? 2 * (c) : 64;                                                              \
            if ((c) <= (n))                                                                        \
                (c) = (n) + 1;                                                                     \
            (a) = xrealloc((a), (size_t)(c) * sizeof(*(a)));                                       \
        }                                                                                          \
    } while (0)

// ----------------------------------------------------------------------------
// the arrays followed --------------------------------------------------------
// ----------------------------------------------------------------------------

typedef struct {
    int sym;       // v_table id (a temporary comp: its real half)
    int temp;      // 1: a temporary array; 0: a global one
    int owner;     // a temporary array's function
    int words;     // its words (a temporary comp: its two halves, real then imaginary)
    int nw;        // u64 words of a set of its words
    int added;     // a temporary array whose declaration the walker met (ovl_add)
    int base, off; // where it goes: the global object it lives in (-1: __ovl), at which word
} aobj;

static aobj *ob;
static int nob, cob;
static int *obj_of, *half_of; // per v_table id: its object (-1: none), the word its half starts at
static int sym_cap;

static int sym_words(int id) {
    int n = v_table[id].size;
    if (v_table[id].dims == AR_2D) {
        n *= v_table[id].cols;
    }
    return n;
}

static void sym_room(void) {
    if (sym_cap >= v_count) {
        return;
    }
    int old = sym_cap;
    sym_cap = v_count + 64;
    obj_of = xrealloc(obj_of, (size_t)sym_cap * sizeof(int));
    half_of = xrealloc(half_of, (size_t)sym_cap * sizeof(int));
    for (int i = old; i < sym_cap; i++) {
        obj_of[i] = -1, half_of[i] = 0;
    }
}

static int obj_new(int sym, int temp, int owner, int words) {
    GROW(ob, nob, cob);
    aobj *o = &ob[nob];
    memset(o, 0, sizeof *o);
    o->sym = sym;
    o->temp = temp;
    o->owner = owner;
    o->words = words;
    o->nw = (words + 63) / 64;
    o->base = -1;
    return nob++;
}

// the object of an array a line names, created for a global on first sight;
// -1 for anything not followed (main's locals, static and const arrays)
static int obj_get(int id) {
    sym_room();
    if (id < 0 || id >= v_count) {
        return -1;
    }
    if (obj_of[id] >= 0) {
        return obj_of[id];
    }
    if (v_table[id].dims <= AR_NONE || v_table[id].owner >= 0 || v_table[id].qual == SQ_CONST) {
        return -1;
    }
    obj_of[id] = obj_new(id, 0, -1, sym_words(id)); // a global: each half of a comp on its own
    return obj_of[id];
}

void ovl_add(int id_var, int size) {
    sym_room();
    if (obj_of[id_var] >= 0) {
        return;
    }
    int comp = v_table[id_var].type == TY_COMP;
    int k = obj_new(id_var, 1, v_table[id_var].owner, size * (comp ? 2 : 1));
    ob[k].added = 1;
    obj_of[id_var] = k;
    half_of[id_var] = 0;
    if (comp) {
        int idi = get_img_id(id_var);
        obj_of[idi] = k;
        half_of[idi] = size;
    }
}

// ----------------------------------------------------------------------------
// what the walker writes ------------------------------------------------------
// ----------------------------------------------------------------------------

enum { K_NEXT, K_JMP, K_CJMP, K_CAL, K_RET };
typedef struct {
    int fid, kind, tgt, op, arg, jnz;
} ains; // tgt: a label (jumps), a function (CAL; -1: the library's)
enum {
    O_OTHER,
    O_SET,
    O_LODV,
    O_LODC
}; // op: SET v, LOD v, LOD of an int literal (arg: v or the literal)
typedef struct {
    int pos, obj, write, lo, hi;
} aacc; // words lo .. hi of the object
typedef struct {
    int pos, obj, lo, hi, h, e;
} akill; // a full rewrite of words lo .. hi on entry to pos
typedef struct {
    int L, G, lo, hi, h, e, ok, rev;
} areg; // l lives inside g while the loop runs (rev: g written over l)

static ains *I;
static int nI, cI;
static aacc *A;
static int nA, cA;
static akill *KL;
static int nK, cK;
static areg *RG;
static int nR, cR;
static char **lab;
static int *labpos;
static int nlab, clab;
static int itr_pos = -1;

static int label(const char *name) {
    for (int i = 0; i < nlab; i++) {
        if (strcmp(lab[i], name) == 0) {
            return i;
        }
    }
    GROW(lab, nlab, clab);
    labpos = xrealloc(labpos, (size_t)clab * sizeof(int));
    lab[nlab] = xstrdup(name);
    labpos[nlab] = -1;
    return nlab++;
}

// the index ranges arrlife_loop_begin found, innermost last
typedef struct {
    int sym, lo, hi;
} ahint;
static ahint *HN;
static int nH, cH;

static char *word(char **s) {
    while (**s && isspace((unsigned char)**s)) {
        (*s)++;
    }
    if (!**s) {
        return NULL;
    }
    char *w = *s;
    while (**s && !isspace((unsigned char)**s)) {
        (*s)++;
    }
    if (**s) {
        *(*s)++ = '\0';
    }
    return w;
}

// a line that reaches an array by its name: LDI, STI, ILI, ISI (index in the
// acc) and the forms with a constant offset (_V)
static int arr_mn(const char *mn) {
    size_t n = strlen(mn);
    return strstr(mn, "LDI") || strstr(mn, "STI") || strstr(mn, "ILI") || strstr(mn, "ISI") ||
           (n > 2 && strcmp(mn + n - 2, "_V") == 0);
}

static int indirect_mn(const char *mn) {
    return strstr(mn, "LDI") || strstr(mn, "STI") || strstr(mn, "ILI") || strstr(mn, "ISI");
}

void ovl_note(const char *text) {
    char *s = xstrdup(text), *rest = s;
    char *tok = word(&rest);
    while (tok && tok[0] == '@') {
        int li = label(tok + 1); // first: it may move labpos
        labpos[li] = nI;
        tok = word(&rest);
    }
    if (tok && strcmp(tok, "#ITRAD") == 0) {
        itr_pos = nI; // the restart point: the next line
    }
    if (!tok || tok[0] == '#' || !asm_is_mnemonic(tok)) {
        free(s);
        return;
    }

    GROW(I, nI, cI);
    ains *in = &I[nI];
    // a function's last RET (and main's @fim JMP fim) is written after the
    // walker left its body: it belongs to the function just written; the
    // globals' initialisers, before any function, belong to none
    in->fid = ectx.emit_fid >= 0 ? ectx.emit_fid : nI > 0 ? I[nI - 1].fid : -1;
    in->kind = K_NEXT;
    in->tgt = -1;
    in->op = O_OTHER;
    in->arg = -1;
    in->jnz = 0;
    char *opd = word(&rest), *off = opd ? word(&rest) : NULL;

    if (strcmp(tok, "RET") == 0) {
        in->kind = K_RET;
    } else if (opd && strcmp(tok, "JMP") == 0) {
        in->kind = K_JMP;
        in->tgt = label(opd);
    } else if (opd && (strcmp(tok, "JIZ") == 0 || strcmp(tok, "JNZ") == 0)) {
        in->kind = K_CJMP;
        in->tgt = label(opd);
        in->jnz = tok[1] == 'N';
    } else if (opd && strcmp(tok, "CAL") == 0) {
        in->kind = K_CAL;
        in->tgt = find_var(opd);
    }
    if (opd && !off && (strcmp(tok, "SET") == 0 || strcmp(tok, "LOD") == 0)) {
        int lit =
            isdigit((unsigned char)opd[0]) || (opd[0] == '-' && isdigit((unsigned char)opd[1]));
        if (lit && strchr(opd, '.') == NULL) {
            if (tok[0] == 'L') {
                in->op = O_LODC;
                in->arg = atoi(opd);
            }
        } else if (!lit) {
            in->op = tok[0] == 'S' ? O_SET : O_LODV;
            in->arg = find_var(opd);
        }
    }
    if (in->kind == K_NEXT && opd && (isalpha((unsigned char)opd[0]) || opd[0] == '_')) {
        // any line naming an array touches it: LOD x, SET x, F_MLT x reach
        // its word 0, the _V forms the word of their offset, LDI and STI
        // the word of the index in the acc
        int id = find_var(opd), o = id >= 0 ? obj_get(id) : -1;
        if (o >= 0) {
            int h = half_of[id], n = sym_words(id), lo = 0, hi = n - 1;
            int k = off ? atoi(off) : 0;
            int hint = -1;
            for (int j = nH - 1; j >= 0 && hint < 0; j--) {
                if (HN[j].sym == id) {
                    hint = j;
                }
            }
            if (strcmp(tok, "P_LEA") == 0) {
                lo = 0;
                hi = n - 1;
            } // out(p, a), toma(k, a): BOT and TMB read it whole (#242, #262); in(p, a), cade(k,
              // a): BIN and CDB write it (below)
            else if (!indirect_mn(tok)) {
                lo = hi = arr_mn(tok) ? k : 0;
            } // a word known here
            else if (hint >= 0 && k == 0) {
                lo = HN[hint].lo;
                hi = HN[hint].hi;
            }
            if (lo < 0 || hi >= n) {
                lo = 0;
                hi = n - 1;
            }
            int w = asm_writes_data(tok);
            GROW(A, nA, cA);
            A[nA++] = (aacc){nI, o, w, h + lo, h + hi};
            if (w && strstr(tok, "INC")) {
                GROW(A, nA, cA);
                A[nA++] = (aacc){nI, o, 0, h + lo, h + hi};
            } // INC reads it too
        }
    }
    // in(p, a) (#260): BIN writes the whole array its P_LEA named, and
    // reads none of it, so the P_LEA right before is a write; as a read the
    // array's words would stay live from an older write, and a local array
    // written by in() could not share them
    // cade(k, a) (CDB, #262) writes its array the same way
    if ((strcmp(tok, "BIN") == 0 || strcmp(tok, "CDB") == 0) && nA > 0 && A[nA - 1].pos == nI - 1) {
        A[nA - 1].write = 1;
    }
    nI++;
    free(s);
}

// ----------------------------------------------------------------------------
// the loops: for (k = 0; k < N; k++) -----------------------------------------
// ----------------------------------------------------------------------------

typedef struct {
    int sym, konly, reads, writes, top_store, store_kid, last_read_kid;
} ause;
static ause *AU;
static int nAU, cAU;
static int pk, bad, cur_kid;

static ause *au(int sym) {
    for (int i = 0; i < nAU; i++) {
        if (AU[i].sym == sym) {
            return &AU[i];
        }
    }
    GROW(AU, nAU, cAU);
    AU[nAU] = (ause){sym, 1, 0, 0, 0, -1, -1};
    return &AU[nAU++];
}

static int is_k(expr_node *e) {
    return e && e->kind == EXPR_VAR && e->id == pk;
}

static void scan_expr(expr_node *e) {
    if (!e) {
        return;
    }
    switch (e->kind) {
    case EXPR_LITERAL:
    case EXPR_VAR:
        break;
    case EXPR_BINOP:
    case EXPR_UNOP:
    case EXPR_STDLIB_CALL:
    case EXPR_FUNC_CALL:
        break;
    case EXPR_ARRAY_INDEX: {
        ause *u = au(e->id);
        u->reads = 1;
        u->last_read_kid = cur_kid;
        if (!(is_k(e->left) && !e->right && e->op == 0)) {
            u->konly = 0;
        }
        break;
    }
    case EXPR_PPLUS:
        if (e->left) {
            ause *u = au(e->id);
            u->reads = u->writes = 1;
            u->last_read_kid = cur_kid;
            if (!(is_k(e->left) && !e->right)) {
                u->konly = 0;
            }
        } else if (e->id == pk) {
            bad = 1;
        }
        break;
    default:
        bad = 1;
        break; // the Dirac notation, anything new: not ours to guess
    }
    scan_expr(e->left);
    scan_expr(e->right);
    for (int i = 0; i < e->n_args; i++) {
        scan_expr(e->args[i]);
    }
}

static void scan_stmt(stmt_node *s, int top) {
    if (!s) {
        return;
    }
    switch (s->kind) {
    case STMT_BLOCK:
        for (int i = 0; i < s->kids_n; i++) {
            scan_stmt(s->kids[i], 0);
        }
        break;
    case STMT_ARRAY_ASSIGN: {
        scan_expr(s->rhs);
        scan_expr(s->idx);
        scan_expr(s->idx2);
        ause *u = au(s->id);
        int atk = is_k(s->idx) && !s->idx2 && s->op == 0;
        if (top && atk && !u->top_store) {
            u->top_store = 1;
            u->store_kid = cur_kid;
        } else {
            u->writes = 1;
        }
        if (!atk) {
            u->konly = 0;
        }
        break;
    }
    case STMT_ASSIGN:
    case STMT_COPY:
        if (s->id == pk) {
            bad = 1;
        }
        scan_expr(s->rhs);
        break;
    case STMT_PPLUS:
        if (s->idx) {
            ause *u = au(s->id);
            u->reads = u->writes = 1;
            u->last_read_kid = cur_kid;
            if (!(is_k(s->idx) && !s->idx2)) {
                u->konly = 0;
            }
            scan_expr(s->idx);
            scan_expr(s->idx2);
        } else if (s->id == pk) {
            bad = 1;
        }
        break;
    case STMT_OUT:
    case STMT_TOMA:
    case STMT_VOID_CALL:
        scan_expr(s->rhs);
        break;
    case STMT_IF:
    case STMT_WHILE:
    case STMT_DO:
    case STMT_SWITCH:
        scan_expr(s->cond);
        scan_stmt(s->then_body, 0);
        scan_stmt(s->else_body, 0);
        scan_stmt(s->body, 0);
        break;
    case STMT_CASE_LABEL:
    case STMT_DEFAULT_LABEL:
        break;
    default:
        bad = 1;
        break; // break, continue, return, a declaration, Dirac ...
    }
}

// k for for (k = 0; k < N; k++), with N in *n; -1 when the loop is not of that form
static int loop_head(stmt_node *n, int *nn) {
    stmt_node *in = n->then_body, *st = n->else_body;
    expr_node *c = n->cond;
    if (n->kind != STMT_WHILE || !in || !st || !c) {
        return -1;
    }
    if (in->kind != STMT_ASSIGN || !in->rhs || in->rhs->kind != EXPR_LITERAL) {
        return -1;
    }
    int k = in->id;
    if (v_table[k].type != TY_INT || v_table[k].dims != AR_NONE || v_table[k].owner < 0) {
        return -1; // a local: no callee changes it
    }
    typecheck_expr(in->rhs);
    if (in->rhs->type != TY_INT || atoll(v_table[in->rhs->id].name) != 0) {
        return -1;
    }
    if (c->kind != EXPR_BINOP) {
        return -1;
    }
    expr_node *v = c->left, *l = c->right;
    if (c->op == OP_GT) {
        v = c->right;
        l = c->left;
    } else if (c->op != OP_LT) {
        return -1;
    }
    if (!v || v->kind != EXPR_VAR || v->id != k || !l || l->kind != EXPR_LITERAL) {
        return -1;
    }
    typecheck_expr(l);
    if (l->type != TY_INT) {
        return -1;
    }
    long long N = atoll(v_table[l->id].name);
    if (N < 1 || N > 1000000) {
        return -1;
    }
    int step = 0;
    if (st->kind == STMT_PPLUS && st->id == k && !st->idx && !(st->op & STEP_DEC)) {
        step = 1;
    }
    if (st->kind == STMT_ASSIGN && st->id == k && st->rhs && st->rhs->kind == EXPR_BINOP &&
        st->rhs->op == OP_ADD) {
        expr_node *a = st->rhs->left, *b = st->rhs->right;
        if (a && a->kind == EXPR_LITERAL) {
            expr_node *t = a;
            a = b;
            b = t;
        }
        if (a && a->kind == EXPR_VAR && a->id == k && b && b->kind == EXPR_LITERAL) {
            typecheck_expr(b);
            step = b->type == TY_INT && atoll(v_table[b->id].name) == 1;
        }
    }
    if (!step) {
        return -1;
    }
    *nn = (int)N;
    return k;
}

typedef struct {
    int nh0, nr0;
} aframe;
static aframe *FR;
static int nF, cF;

void arrlife_loop_begin(stmt_node *n) {
    GROW(FR, nF, cF);
    FR[nF++] = (aframe){nH, nR};
    int N, k = loop_head(n, &N);
    if (k < 0) {
        return;
    }

    pk = k;
    bad = 0;
    nAU = 0;
    stmt_node *b = n->body;
    if (b && b->kind == STMT_BLOCK) {
        for (int i = 0; i < b->kids_n; i++) {
            cur_kid = i;
            scan_stmt(b->kids[i], 1);
        }
    } else {
        cur_kid = 0;
        scan_stmt(b, 1);
    }
    if (bad) {
        return;
    }

    for (int i = 0; i < nAU; i++) {
        ause *u = &AU[i];
        int n_el = sym_words(u->sym);
        if (n_el < N) {
            continue; // past its end: not ours to read
        }
        int comp = v_table[u->sym].type == TY_COMP;
        if (u->konly) {
            GROW(HN, nH, cH);
            HN[nH++] = (ahint){u->sym, 0, N - 1};
            if (comp) {
                GROW(HN, nH, cH);
                HN[nH++] = (ahint){get_img_id(u->sym), 0, N - 1};
            }
        }
        // a full rewrite of words 0 .. N-1, on entry to the loop
        if (u->top_store && !u->reads) {
            int ids[2] = {u->sym, comp ? get_img_id(u->sym) : -1};
            for (int j = 0; j < 2; j++) {
                if (ids[j] < 0) {
                    continue;
                }
                int o = obj_get(ids[j]);
                if (o < 0) {
                    continue;
                }
                int h = half_of[ids[j]];
                GROW(KL, nK, cK);
                KL[nK++] = (akill){nI, o, h, h + N - 1, nI, -1};
            }
        }
    }
    // l written over g, element by element (plain arrays, l temporary, g global)
    for (int i = 0; i < nAU; i++) {
        ause *l = &AU[i];
        if (!l->top_store || l->reads || l->writes || !l->konly ||
            v_table[l->sym].type == TY_COMP) {
            continue;
        }
        int lo = obj_get(l->sym);
        if (lo < 0 || !ob[lo].temp) {
            continue;
        }
        for (int j = 0; j < nAU; j++) {
            ause *g = &AU[j];
            if (j == i || !g->reads || g->writes || g->top_store || !g->konly ||
                v_table[g->sym].type == TY_COMP) {
                continue;
            }
            if (g->last_read_kid > l->store_kid) {
                continue;
            }
            int go = obj_get(g->sym);
            if (go < 0 || ob[go].temp) {
                continue;
            }
            GROW(RG, nR, cR);
            RG[nR++] = (areg){lo, go, 0, N - 1, nI, -1, 0, 0};
        }
    }
    // g written over l, element by element: the temporary array's last reads,
    // at k, come before the global's store at k
    for (int i = 0; i < nAU; i++) {
        ause *g = &AU[i];
        if (!g->top_store || g->reads || g->writes || !g->konly ||
            v_table[g->sym].type == TY_COMP) {
            continue;
        }
        int go = obj_get(g->sym);
        if (go < 0 || ob[go].temp) {
            continue;
        }
        for (int j = 0; j < nAU; j++) {
            ause *l = &AU[j];
            if (j == i || !l->reads || l->writes || l->top_store || !l->konly ||
                v_table[l->sym].type == TY_COMP) {
                continue;
            }
            if (l->last_read_kid > g->store_kid) {
                continue;
            }
            int lo = obj_get(l->sym);
            if (lo < 0 || !ob[lo].temp) {
                continue;
            }
            GROW(RG, nR, cR);
            RG[nR++] = (areg){lo, go, 0, N - 1, nI, -1, 0, 1};
        }
    }
}

void arrlife_loop_end(stmt_node *n) {
    (void)n;
    if (nF == 0) {
        return;
    }
    aframe f = FR[--nF];
    for (int i = f.nr0; i < nR; i++) {
        if (RG[i].e < 0) {
            RG[i].e = nI;
        }
    }
    for (int i = 0; i < nK; i++) {
        if (KL[i].e < 0) {
            KL[i].e = nI;
        }
    }
    nH = f.nh0;
}

// ----------------------------------------------------------------------------
// sets of words --------------------------------------------------------------
// ----------------------------------------------------------------------------

static void bs_range(u64 *s, int lo, int hi) {
    for (int b = lo; b <= hi; b++) {
        s[b >> 6] |= 1ULL << (b & 63);
    }
}

// ----------------------------------------------------------------------------
// the flow and the words in use -----------------------------------------------
// ----------------------------------------------------------------------------

static int *acc0,
    *accn; // per line: its accesses, A[acc0[p] .. acc0[p] + accn[p] - 1] (sorted copy)
static aacc *AS;
static int *ent;           // per function: the line of its label (-1: never written)
static int *retv;          // per RET: the constant it returns, 0 or 1 (anything else), -1 unknown
static int *zsucc, *nsucc; // per CAL whose value a JIZ/JNZ tests: the line after a 0, after
                           // anything else (-1: none)
static int *jmpl;          // per such CAL: the line of the test

// what is needed after the RET of line p, from exitn: per function, after a
// return of 0 and after a return of anything else
static void exit_need(const u64 *exitn, int p, int nw, u64 *out) {
    const u64 *e = &exitn[(size_t)I[p].fid * 2 * nw];
    for (int i = 0; i < nw; i++) {
        out[i] |= retv[p] == 0 ? e[i] : retv[p] == 1 ? e[nw + i] : e[i] | e[nw + i];
    }
}
static int nfun;

static int line_ok(int p) {
    return p >= 0 && p < nI;
}

// the words of object o that the entry kills on the edge from p - 1 into p
static void ekill(int o, int p, u64 *s) {
    for (int i = 0; i < nK; i++) {
        if (KL[i].obj == o && KL[i].pos == p) {
            bs_range(s, KL[i].lo, KL[i].hi);
        }
    }
}

// backward: need[p] = the words of o a read can follow, just before line p.
// lo .. hi: the lines it runs over; exitn: per function, what is needed after
// its RETs of 0 and of anything else (NULL: nothing); up: per function, what a call of it reads
// first (globals only); itr: the restart point adds its needs everywhere
static void solve_need(int o, u64 *need, int lo, int hi, u64 *exitn, u64 *up, int itr,
                       const u64 *ck) {
    int nw = ob[o].nw;
    u64 *out = xmalloc((size_t)nw * sizeof(u64)), *kk = xmalloc((size_t)nw * sizeof(u64));
    for (int changed = 1; changed;) {
        changed = 0;
        for (int p = hi; p >= lo; p--) {
            memset(out, 0, (size_t)nw * sizeof(u64));
            ains *in = &I[p];
            int fall = in->kind == K_NEXT || in->kind == K_CAL || in->kind == K_CJMP;
            if (in->kind == K_CAL && ck && in->tgt >= 0 && in->tgt < nfun) {
                // a call: what follows it, less what the callee always
                // rewrites before it returns (on each branch of a test of
                // its value, before a return of 0 or of anything else)
                const u64 *k0 = &ck[(size_t)in->tgt * 2 * nw], *kn = k0 + nw;
                if (zsucc[p] >= 0) {
                    for (int b = 0; b < 2; b++) {
                        int q = b ? nsucc[p] : zsucc[p];
                        memset(kk, 0, (size_t)nw * sizeof(u64));
                        if (q == jmpl[p] + 1) {
                            ekill(o, q, kk);
                        }
                        for (int i = 0; i < nw; i++) {
                            out[i] |= need[(size_t)q * nw + i] & ~kk[i] & ~(b ? kn[i] : k0[i]);
                        }
                    }
                } else if (p + 1 <= hi) {
                    memset(kk, 0, (size_t)nw * sizeof(u64));
                    ekill(o, p + 1, kk);
                    for (int i = 0; i < nw; i++) {
                        out[i] |= need[(size_t)(p + 1) * nw + i] & ~kk[i] & ~(k0[i] & kn[i]);
                    }
                }
            } else if (fall && p + 1 <= hi) {
                memset(kk, 0, (size_t)nw * sizeof(u64));
                ekill(o, p + 1, kk);
                for (int i = 0; i < nw; i++) {
                    out[i] |= need[(size_t)(p + 1) * nw + i] & ~kk[i];
                }
            }
            if ((in->kind == K_JMP || in->kind == K_CJMP) && in->tgt >= 0) {
                int t = labpos[in->tgt];
                if (t >= lo && t <= hi) {
                    for (int i = 0; i < nw; i++) {
                        out[i] |= need[(size_t)t * nw + i];
                    }
                }
            }
            if (in->kind == K_RET && exitn && in->fid >= 0) {
                exit_need(exitn, p, nw, out);
            }
            if (itr && line_ok(itr_pos)) {
                for (int i = 0; i < nw; i++) {
                    out[i] |= need[(size_t)itr_pos * nw + i];
                }
            }
            if (in->kind == K_CAL && up && in->tgt >= 0 && in->tgt < nfun) {
                for (int i = 0; i < nw; i++) {
                    out[i] |= up[(size_t)in->tgt * nw + i];
                }
            }
            // the lines' own reads and the words a store at a known word rewrites
            int rd = 0;
            for (int a = acc0[p]; a < acc0[p] + accn[p]; a++) {
                if (AS[a].obj == o && !AS[a].write) {
                    rd = 1;
                }
            }
            for (int a = acc0[p]; a < acc0[p] + accn[p]; a++) {
                if (AS[a].obj != o) {
                    continue;
                }
                if (AS[a].write && !rd && AS[a].lo == AS[a].hi) {
                    out[AS[a].lo >> 6] &= ~(1ULL << (AS[a].lo & 63));
                }
                if (!AS[a].write) {
                    bs_range(out, AS[a].lo, AS[a].hi);
                }
            }
            u64 *np = &need[(size_t)p * nw];
            if (memcmp(np, out, (size_t)nw * sizeof(u64))) {
                memcpy(np, out, (size_t)nw * sizeof(u64));
                changed = 1;
            }
        }
    }
    free(out);
    free(kk);
}

// what object o needs just after line p (from need of the lines after it)
static void need_after(int o, const u64 *need, int lo, int hi, const u64 *exitn, int p, u64 *out) {
    int nw = ob[o].nw;
    memset(out, 0, (size_t)nw * sizeof(u64));
    ains *in = &I[p];
    int fall = in->kind == K_NEXT || in->kind == K_CAL || in->kind == K_CJMP;
    u64 *kk = xcalloc((size_t)nw, sizeof(u64));
    if (fall && p + 1 <= hi) {
        ekill(o, p + 1, kk);
        for (int i = 0; i < nw; i++) {
            out[i] |= need[(size_t)(p + 1) * nw + i] & ~kk[i];
        }
    }
    if ((in->kind == K_JMP || in->kind == K_CJMP) && in->tgt >= 0) {
        int t = labpos[in->tgt];
        if (t >= lo && t <= hi) {
            for (int i = 0; i < nw; i++) {
                out[i] |= need[(size_t)t * nw + i];
            }
        }
    }
    if (in->kind == K_RET && exitn && in->fid >= 0) {
        exit_need(exitn, p, nw, out);
    }
    free(kk);
}

// forward, a temporary array: born[p] = its words a write can reach, just
// before line p, in one call of its function (lines lo .. hi)
static void solve_born(int o, u64 *born, int lo, int hi) {
    int nw = ob[o].nw;
    u64 *outp = xcalloc((size_t)(hi - lo + 1) * nw, sizeof(u64));
    for (int changed = 1; changed;) {
        changed = 0;
        for (int p = lo; p <= hi; p++) {
            u64 *bo = &outp[(size_t)(p - lo) * nw], *bi = &born[(size_t)(p - lo) * nw];
            for (int i = 0; i < nw; i++) {
                bo[i] = bi[i];
            }
            for (int a = acc0[p]; a < acc0[p] + accn[p]; a++) {
                if (AS[a].obj == o && AS[a].write) {
                    bs_range(bo, AS[a].lo, AS[a].hi);
                }
            }
            ains *in = &I[p];
            int succ[2], ns = 0;
            if ((in->kind == K_NEXT || in->kind == K_CAL || in->kind == K_CJMP) && p + 1 <= hi) {
                succ[ns++] = p + 1;
            }
            if ((in->kind == K_JMP || in->kind == K_CJMP) && in->tgt >= 0 &&
                labpos[in->tgt] >= lo && labpos[in->tgt] <= hi) {
                succ[ns++] = labpos[in->tgt];
            }
            for (int j = 0; j < ns; j++) {
                u64 *bs = &born[(size_t)(succ[j] - lo) * nw];
                for (int i = 0; i < nw; i++) {
                    if ((bs[i] | bo[i]) != bs[i]) {
                        bs[i] |= bo[i];
                        changed = 1;
                    }
                }
            }
        }
    }
    free(outp);
}

// forward, for all paths, a global: the words of o each function always
// rewrites before a return of 0 (ck[f][0]) and of anything else (ck[f][1]):
// a full rewrite on the edge into a loop, a store at a known word, a call's
// own (both kinds); where paths meet, only what every one rewrote. A function
// with no return of a kind rewrites everything before it (it never happens)
static int *pr0, *prn; // per line: its predecessors, PR[pr0[p] .. pr0[p] + prn[p] - 1]
static int *PR;

static void solve_ck(int o, u64 *ck) {
    int nw = ob[o].nw;
    for (size_t i = 0; i < (size_t)nfun * 2 * nw; i++) {
        ck[i] = 0;
    }
    u64 *kin = xmalloc((size_t)nI * nw * sizeof(u64) + 8), *t = xmalloc((size_t)nw * sizeof(u64)),
        *kk = xmalloc((size_t)nw * sizeof(u64));
    u64 *nk = xmalloc((size_t)nfun * 2 * nw * sizeof(u64) + 8);
    for (int outer = 1; outer;) {
        for (size_t i = 0; i < (size_t)nI * nw; i++) {
            kin[i] = ~0ULL;
        }
        for (int f = 0; f < nfun; f++) {
            if (ent[f] >= 0) {
                memset(&kin[(size_t)ent[f] * nw], 0, (size_t)nw * sizeof(u64));
            }
        }
// the words written by line p, added to what came in
#define KOUT(p, dst)                                                                               \
    do {                                                                                           \
        memcpy(dst, &kin[(size_t)(p) * nw], (size_t)nw * sizeof(u64));                             \
        for (int a_ = acc0[p]; a_ < acc0[p] + accn[p]; a_++)                                       \
            if (AS[a_].obj == o && AS[a_].write && AS[a_].lo == AS[a_].hi)                         \
                dst[AS[a_].lo >> 6] |= 1ULL << (AS[a_].lo & 63);                                   \
        if (I[p].kind == K_CAL && I[p].tgt >= 0 && I[p].tgt < nfun)                                \
            for (int i_ = 0; i_ < nw; i_++)                                                        \
                dst[i_] |=                                                                         \
                    ck[(size_t)I[p].tgt * 2 * nw + i_] & ck[(size_t)I[p].tgt * 2 * nw + nw + i_];  \
    } while (0)
        for (int changed = 1; changed;) {
            changed = 0;
            for (int q = 0; q < nI; q++) {
                int f = I[q].fid;
                if (f >= 0 && ent[f] == q) {
                    continue; // a call's entry: nothing rewritten yet
                }
                if (prn[q] == 0) {
                    continue;
                }
                u64 *ki = &kin[(size_t)q * nw];
                memset(kk, 0, (size_t)nw * sizeof(u64));
                ekill(o, q, kk);
                for (int j = pr0[q]; j < pr0[q] + prn[q]; j++) {
                    int p = PR[j];
                    KOUT(p, t);
                    if (p == q - 1 &&
                        (I[p].kind == K_NEXT || I[p].kind == K_CAL || I[p].kind == K_CJMP)) {
                        for (int i = 0; i < nw; i++) {
                            t[i] |= kk[i];
                        }
                    }
                    for (int i = 0; i < nw; i++) {
                        if ((ki[i] & t[i]) != ki[i]) {
                            ki[i] &= t[i];
                            changed = 1;
                        }
                    }
                }
            }
        }
        // at each RET
        for (size_t i = 0; i < (size_t)nfun * 2 * nw; i++) {
            nk[i] = ~0ULL;
        }
        for (int p = 0; p < nI; p++) {
            if (I[p].kind != K_RET || I[p].fid < 0) {
                continue;
            }
            KOUT(p, t);
            u64 *d = &nk[(size_t)I[p].fid * 2 * nw];
            for (int i = 0; i < nw; i++) {
                if (retv[p] != 1) {
                    d[i] &= t[i];
                }
                if (retv[p] != 0) {
                    d[nw + i] &= t[i];
                }
            }
        }
#undef KOUT
        outer = 0;
        for (size_t i = 0; i < (size_t)nfun * 2 * nw; i++) {
            if (nk[i] != ck[i]) {
                outer = 1;
                break;
            }
        }
        memcpy(ck, nk, (size_t)nfun * 2 * nw * sizeof(u64));
    }
    free(kin);
    free(t);
    free(kk);
    free(nk);
}

// ----------------------------------------------------------------------------
// the result -----------------------------------------------------------------
// ----------------------------------------------------------------------------

static int *ord_t;
static int n_t; // the temporary arrays placed, in the order ovl_put writes them
static int ovl_top;

// __ovl and the arrays in it, after #PRNAME (the halves of a comp: types 3 and 4, as #array)
static void put_arrayo(FILE *f, int k, const char *base, int off) {
    int id = ob[k].sym, type = v_table[id].type, n = ob[k].words / (type == TY_COMP ? 2 : 1);
    if (type == TY_COMP) {
        fprintf(f, "#arrayo %s 3 %d %s %d\n", v_table[id].name, n, base, off);
        fprintf(f, "#arrayo %s 4 %d %s %d\n", sym(get_img_id(id))->name, n, base, off + n);
    } else {
        fprintf(f, "#arrayo %s %d %d %s %d\n", v_table[id].name, type, n, base, off);
    }
}

static void ovl_put(FILE *f) {
    fprintf(f, "#array __ovl 1 %d\n", ovl_top);
    for (int i = 0; i < n_t; i++) {
        if (ob[ord_t[i]].base < 0) {
            put_arrayo(f, ord_t[i], "__ovl", ob[ord_t[i]].off);
        }
    }
}

// the arrays inside globals, right before main: after the globals' #array lines
static void host_put(FILE *f) {
    for (int i = 0; i < n_t; i++) {
        int k = ord_t[i];
        if (ob[k].base >= 0) {
            put_arrayo(f, k, v_table[ob[ob[k].base].sym].name, ob[k].off);
        }
    }
}

void ovl_finish(const char *asm_file) {
    int ntemp = 0;
    for (int o = 0; o < nob; o++) {
        if (ob[o].temp && ob[o].added) {
            ntemp++;
        }
    }
    if (ntemp == 0) {
        return;
    }

    nfun = v_count;
    // the accesses, line by line ----------------------------------------------
    acc0 = xcalloc((size_t)nI + 1, sizeof(int));
    accn = xcalloc((size_t)nI + 1, sizeof(int));
    for (int a = 0; a < nA; a++) {
        accn[A[a].pos]++;
    }
    for (int p = 1; p <= nI; p++) {
        acc0[p] = acc0[p - 1] + accn[p - 1];
    }
    AS = xmalloc((size_t)(nA + 1) * sizeof(aacc));
    int *fill = xcalloc((size_t)nI + 1, sizeof(int));
    for (int a = 0; a < nA; a++) {
        AS[acc0[A[a].pos] + fill[A[a].pos]++] = A[a];
    }
    free(fill);

    // each function's lines and entry --------------------------------------
    int *flo = xmalloc((size_t)nfun * sizeof(int)), *fhi = xmalloc((size_t)nfun * sizeof(int));
    ent = xmalloc((size_t)nfun * sizeof(int));
    for (int f = 0; f < nfun; f++) {
        flo[f] = fhi[f] = ent[f] = -1;
    }
    for (int p = 0; p < nI; p++) {
        int f = I[p].fid;
        if (f >= 0) {
            if (flo[f] < 0) {
                flo[f] = p;
            }
            fhi[f] = p;
        }
    }
    for (int f = 0; f < nfun; f++) {
        if (flo[f] >= 0) {
            ent[f] = flo[f];
        }
    }

    // the constant each RET returns, and the calls whose value a JIZ or JNZ tests
    char *labd = xcalloc((size_t)nI + 1, 1); // a label lands on the line
    for (int l = 0; l < nlab; l++) {
        if (labpos[l] >= 0 && labpos[l] < nI) {
            labd[labpos[l]] = 1;
        }
    }
    retv = xmalloc((size_t)nI * sizeof(int));
    zsucc = xmalloc((size_t)nI * sizeof(int));
    nsucc = xmalloc((size_t)nI * sizeof(int));
    jmpl = xmalloc((size_t)nI * sizeof(int));
    for (int p = 0; p < nI; p++) {
        retv[p] = -1;
        zsucc[p] = nsucc[p] = jmpl[p] = -1;
        if (I[p].kind == K_RET && p > 0 && !labd[p] && I[p - 1].op == O_LODC &&
            I[p - 1].fid == I[p].fid) {
            retv[p] = I[p - 1].arg != 0;
        }
        if (I[p].kind != K_CAL || I[p].tgt < 0) {
            continue;
        }
        int q = p + 1, v = -1;
        if (q < nI && !labd[q] && I[q].op == O_SET) {
            v = I[q].arg;
            q++;
        }
        if (v >= 0 && q < nI && !labd[q] && I[q].op == O_LODV && I[q].arg == v) {
            q++;
        }
        if (q < nI && !labd[q] && I[q].kind == K_CJMP && I[q].tgt >= 0 && labpos[I[q].tgt] >= 0) {
            int taken = labpos[I[q].tgt], fall = q + 1;
            jmpl[p] = q;
            zsucc[p] = I[q].jnz ? fall : taken; // JIZ jumps on zero, JNZ on anything else
            nsucc[p] = I[q].jnz ? taken : fall;
        }
    }
    free(labd);

    // each line's predecessors
    pr0 = xcalloc((size_t)nI + 1, sizeof(int));
    prn = xcalloc((size_t)nI + 1, sizeof(int));
    for (int pass = 0; pass < 2; pass++) {
        if (pass) {
            for (int p = 1; p <= nI; p++) {
                pr0[p] = pr0[p - 1] + prn[p - 1];
            }
            PR = xmalloc((size_t)(pr0[nI] + 1) * sizeof(int));
            memset(prn, 0, (size_t)nI * sizeof(int));
        }
        for (int p = 0; p < nI; p++) {
            int succ[2], ns = 0;
            if ((I[p].kind == K_NEXT || I[p].kind == K_CAL || I[p].kind == K_CJMP) && p + 1 < nI) {
                succ[ns++] = p + 1;
            }
            if ((I[p].kind == K_JMP || I[p].kind == K_CJMP) && I[p].tgt >= 0 &&
                labpos[I[p].tgt] >= 0) {
                succ[ns++] = labpos[I[p].tgt];
            }
            for (int j = 0; j < ns; j++) {
                if (pass) {
                    PR[pr0[succ[j]] + prn[succ[j]]] = p;
                }
                prn[succ[j]]++;
            }
        }
    }
    // globals: what each function reads first, may write, needs after its RET,
    // and need everywhere; a full rewrite a callee can see before it is over
    // does not count (and everything is worked out again without it)
    int ng = 0;
    for (int o = 0; o < nob; o++) {
        if (!ob[o].temp) {
            ng++;
        }
    }
    u64 **gneed = xcalloc((size_t)nob, sizeof(u64 *)), **gup = xcalloc((size_t)nob, sizeof(u64 *));
    u64 **gwr = xcalloc((size_t)nob, sizeof(u64 *)), **gexit = xcalloc((size_t)nob, sizeof(u64 *));
    u64 **gck = xcalloc((size_t)nob, sizeof(u64 *));
    for (int redo = 1; redo;) {
        redo = 0;
        for (int o = 0; o < nob; o++) {
            if (ob[o].temp) {
                continue;
            }
            int nw = ob[o].nw;
            free(gneed[o]);
            free(gup[o]);
            free(gwr[o]);
            free(gexit[o]);
            free(gck[o]);
            gck[o] = xcalloc((size_t)nfun * 2 * nw + 1, sizeof(u64));
            gneed[o] = xcalloc((size_t)nI * nw + 1, sizeof(u64));
            gup[o] = xcalloc((size_t)nfun * nw + 1, sizeof(u64));
            gwr[o] = xcalloc((size_t)nfun * nw + 1, sizeof(u64));
            gexit[o] = xcalloc((size_t)nfun * 2 * nw + 1, sizeof(u64));
            // may write: a function's own stores and its callees'
            for (int a = 0; a < nA; a++) {
                if (A[a].obj == o && A[a].write && I[A[a].pos].fid >= 0) {
                    bs_range(&gwr[o][(size_t)I[A[a].pos].fid * nw], A[a].lo, A[a].hi);
                }
            }
            for (int changed = 1; changed;) {
                changed = 0;
                for (int p = 0; p < nI; p++) {
                    if (I[p].kind == K_CAL && I[p].tgt >= 0 && I[p].fid >= 0) {
                        for (int i = 0; i < nw; i++) {
                            u64 *d = &gwr[o][(size_t)I[p].fid * nw + i],
                                v = gwr[o][(size_t)I[p].tgt * nw + i];
                            if ((*d | v) != *d) {
                                *d |= v;
                                changed = 1;
                            }
                        }
                    }
                }
            }
            solve_ck(o, gck[o]);
            // reads first: needs at each entry with nothing needed after the RETs
            for (int changed = 1; changed;) {
                solve_need(o, gneed[o], 0, nI - 1, NULL, gup[o], 0, gck[o]);
                changed = 0;
                for (int f = 0; f < nfun; f++) {
                    if (ent[f] >= 0 &&
                        memcmp(&gup[o][(size_t)f * nw], &gneed[o][(size_t)ent[f] * nw],
                               (size_t)nw * sizeof(u64))) {
                        memcpy(&gup[o][(size_t)f * nw], &gneed[o][(size_t)ent[f] * nw],
                               (size_t)nw * sizeof(u64));
                        changed = 1;
                    }
                }
            }
            // needs after each RET: what any caller needs after the call, on
            // the branch its test takes for that return value
            u64 *t = xmalloc((size_t)2 * nw * sizeof(u64)), *kk = xmalloc((size_t)nw * sizeof(u64));
            for (int changed = 1; changed;) {
                solve_need(o, gneed[o], 0, nI - 1, gexit[o], gup[o], 1, gck[o]);
                changed = 0;
                for (int p = 0; p < nI; p++) {
                    if (I[p].kind != K_CAL || I[p].tgt < 0) {
                        continue;
                    }
                    if (zsucc[p] < 0) {
                        need_after(o, gneed[o], 0, nI - 1, gexit[o], p, t);
                        memcpy(t + nw, t, (size_t)nw * sizeof(u64));
                    } else {
                        for (int b = 0; b < 2; b++) {
                            int q = b ? nsucc[p] : zsucc[p];
                            memset(kk, 0, (size_t)nw * sizeof(u64));
                            if (q == jmpl[p] + 1) {
                                ekill(o, q, kk); // the fall-through edge
                            }
                            for (int i = 0; i < nw; i++) {
                                t[b * nw + i] = gneed[o][(size_t)q * nw + i] & ~kk[i];
                            }
                            if (line_ok(itr_pos)) {
                                for (int i = 0; i < nw; i++) {
                                    t[b * nw + i] |= gneed[o][(size_t)itr_pos * nw + i];
                                }
                            }
                        }
                    }
                    for (int i = 0; i < 2 * nw; i++) {
                        u64 *d = &gexit[o][(size_t)I[p].tgt * 2 * nw + i];
                        if ((*d | t[i]) != *d) {
                            *d |= t[i];
                            changed = 1;
                        }
                    }
                }
            }
            free(t);
            free(kk);
        }
        // a rewrite of a global inside a loop that calls a function reading
        // those words first is not one
        for (int i = 0; i < nK; i++) {
            int o = KL[i].obj;
            if (ob[o].temp || KL[i].e < 0) {
                continue;
            }
            for (int p = KL[i].h; p < KL[i].e && p < nI; p++) {
                if (I[p].kind != K_CAL || I[p].tgt < 0) {
                    continue;
                }
                u64 *u = &gup[o][(size_t)I[p].tgt * ob[o].nw];
                int hit = 0;
                for (int b = KL[i].lo; b <= KL[i].hi && !hit; b++) {
                    hit = (u[b >> 6] >> (b & 63)) & 1;
                }
                if (hit) {
                    KL[i] = KL[--nK];
                    i--;
                    redo = 1;
                    break;
                }
            }
        }
    }
    (void)ng;

    // temporary arrays: in use, across each line, written ---------------------
    u64 **tneed = xcalloc((size_t)nob, sizeof(u64 *)),
        **tborn = xcalloc((size_t)nob, sizeof(u64 *));
    for (int o = 0; o < nob; o++) {
        if (!ob[o].temp || !ob[o].added) {
            continue;
        }
        int f = ob[o].owner;
        if (f < 0 || flo[f] < 0) {
            continue;
        }
        int nw = ob[o].nw, lo = flo[f], hi = fhi[f];
        tneed[o] = xcalloc((size_t)nI * nw + 1, sizeof(u64));
        solve_need(o, tneed[o], lo, hi, NULL, NULL, 0, NULL);
        tborn[o] = xcalloc((size_t)(hi - lo + 1) * nw + 1, sizeof(u64));
        solve_born(o, tborn[o], lo, hi);
    }

    // per temporary array and line: any word in use before it, in use across it, written by it
    int nt = 0;
    int *tix = xmalloc((size_t)nob * sizeof(int)); // the temporary arrays, in the walker's order
    for (int o = 0; o < nob; o++) {
        if (ob[o].temp && ob[o].added) {
            tix[nt++] = o;
        }
    }
    char **inuse = xcalloc((size_t)nt, sizeof(char *)),
         **across = xcalloc((size_t)nt, sizeof(char *));
    char **wrote = xcalloc((size_t)nt, sizeof(char *));
    for (int i = 0; i < nt; i++) {
        int o = tix[i], f = ob[o].owner;
        if (!tneed[o]) {
            continue;
        }
        int nw = ob[o].nw, lo = flo[f], hi = fhi[f];
        inuse[i] = xcalloc((size_t)(hi - lo + 1), 1);
        across[i] = xcalloc((size_t)(hi - lo + 1), 1);
        wrote[i] = xcalloc((size_t)(hi - lo + 1), 1);
        u64 *t = xmalloc((size_t)nw * sizeof(u64));
        for (int p = lo; p <= hi; p++) {
            u64 *bn = &tborn[o][(size_t)(p - lo) * nw], *nd = &tneed[o][(size_t)p * nw];
            need_after(o, tneed[o], lo, hi, NULL, p, t);
            for (int k = 0; k < nw; k++) {
                if (bn[k] & nd[k]) {
                    inuse[i][p - lo] = 1;
                }
                if (bn[k] & t[k]) {
                    across[i][p - lo] = 1;
                }
            }
            for (int a = acc0[p]; a < acc0[p] + accn[p]; a++) {
                if (AS[a].obj == o && AS[a].write) {
                    wrote[i][p - lo] = 1;
                }
            }
        }
        free(t);
    }

    // what is in use while each function runs (live_at[g][i]) --------------
    char *live_at = xcalloc((size_t)nfun * nt + 1, 1);
    for (int changed = 1; changed;) {
        changed = 0;
        for (int p = 0; p < nI; p++) {
            if (I[p].kind != K_CAL || I[p].tgt < 0 || I[p].fid < 0) {
                continue;
            }
            int f = I[p].fid, g = I[p].tgt;
            for (int i = 0; i < nt; i++) {
                int in = live_at[(size_t)f * nt + i] ||
                         (ob[tix[i]].owner == f && across[i] && across[i][p - flo[f]]);
                if (in && !live_at[(size_t)g * nt + i]) {
                    live_at[(size_t)g * nt + i] = 1;
                    changed = 1;
                }
            }
        }
    }

    // two temporary arrays clash ---------------------------------------------
    char *clash = xcalloc((size_t)nt * nt + 1, 1);
    for (int a = 0; a < nt; a++) {
        for (int b = a + 1; b < nt; b++) {
            int fa = ob[tix[a]].owner, fb = ob[tix[b]].owner, c = 0;
            if (fa == fb) {
                if (inuse[a] && inuse[b]) {
                    for (int p = 0; p <= fhi[fa] - flo[fa] && !c; p++) {
                        c = (inuse[a][p] && inuse[b][p]) || (wrote[a][p] && across[b][p]) ||
                            (wrote[b][p] && across[a][p]);
                    }
                }
            } else {
                c = live_at[(size_t)fb * nt + a] || live_at[(size_t)fa * nt + b];
            }
            clash[a * nt + b] = clash[b * nt + a] = (char)c;
        }
    }

    // the loops that write l over g, checked ---------------------------------
    for (int r = 0; r < nR; r++) {
        areg *R = &RG[r];
        int g = R->G, nw = ob[g].nw;
        R->ok = R->e >= 0 && R->e <= nI;
        for (int p = R->h; R->ok && p < R->e && p < nI; p++) {
            if (I[p].kind != K_CAL || I[p].tgt < 0) {
                continue;
            }
            u64 *u = &gup[g][(size_t)I[p].tgt * nw], *w = &gwr[g][(size_t)I[p].tgt * nw];
            for (int b = R->lo; b <= R->hi; b++) {
                if (((u[b >> 6] | w[b >> 6]) >> (b & 63)) & 1) {
                    R->ok = 0;
                    break;
                }
            }
        }
        if (R->ok) // what the loop wrote over is not needed after it
        {
            int x = R->rev ? R->L : g, xw = ob[x].nw;
            u64 *t = xcalloc((size_t)xw, sizeof(u64));
            u64 *src = R->rev ? tneed[x] : gneed[x];
            if (R->e < nI && src) {
                memcpy(t, &src[(size_t)R->e * xw], (size_t)xw * sizeof(u64));
            }
            for (int b = R->lo; b <= R->hi; b++) {
                if ((t[b >> 6] >> (b & 63)) & 1) {
                    R->ok = 0;
                    break;
                }
            }
            free(t);
        }
    }

    // the largest first, each where it clashes with nothing ---------------------
    ord_t = xmalloc((size_t)nt * sizeof(int));
    n_t = nt;
    int *ordi = xmalloc((size_t)nt * sizeof(int));
    for (int i = 0; i < nt; i++) {
        ordi[i] = i;
    }
    for (int i = 1; i < nt; i++) {
        for (int j = i; j > 0 && ob[tix[ordi[j]]].words > ob[tix[ordi[j - 1]]].words; j--) {
            int t = ordi[j];
            ordi[j] = ordi[j - 1];
            ordi[j - 1] = t;
        }
    }
    int *placed = xcalloc((size_t)nt, sizeof(int));
    int sum = 0, hosted = 0, sum_ovl = 0;
    ovl_top = 0;
    char *hostlist = xstrdup("");
    for (int q = 0; q < nt; q++) {
        int i = ordi[q], o = tix[i], w = ob[o].words, f = ob[o].owner;
        sum += w;
        int done = 0;
        // inside a global that is not in use while this array is
        for (int g = 0; g < nob && !done && tneed[o]; g++) {
            if (ob[g].temp || ob[g].words < w || v_table[ob[g].sym].type == TY_COMP) {
                continue;
            }
            int ok = 1;
            for (int j = 0; j < nt && ok; j++) {
                if (placed[j] && ob[tix[j]].base == g && clash[i * nt + j]) {
                    ok = 0;
                }
            }
            if (!ok) {
                continue;
            }
            // the global's words against this array's, line by line in its function
            int nw = ob[o].nw, gw = ob[g].nw, lo = flo[f], hi = fhi[f];
            u64 *gn = xmalloc((size_t)gw * sizeof(u64)), *ga = xmalloc((size_t)gw * sizeof(u64));
            u64 *tn = xmalloc((size_t)nw * sizeof(u64)), *ex = xmalloc((size_t)nw * sizeof(u64));
            u64 *lw = xmalloc((size_t)nw * sizeof(u64)), *gwp = xmalloc((size_t)gw * sizeof(u64));
            for (int p = lo; p <= hi && ok; p++) {
                u64 *bn = &tborn[o][(size_t)(p - lo) * nw], *nd = &tneed[o][(size_t)p * nw];
                memcpy(gn, &gneed[g][(size_t)p * gw], (size_t)gw * sizeof(u64));
                need_after(g, gneed[g], 0, nI - 1, gexit[g], p, ga);
                if (line_ok(itr_pos)) {
                    for (int k = 0; k < gw; k++) {
                        ga[k] |= gneed[g][(size_t)itr_pos * gw + k];
                    }
                }
                need_after(o, tneed[o], lo, hi, NULL, p, tn);
                memset(ex, 0, (size_t)nw * sizeof(u64));
                memset(lw, 0, (size_t)nw * sizeof(u64));
                memset(gwp, 0, (size_t)gw * sizeof(u64));
                for (int r = 0; r < nR; r++) {
                    if (RG[r].ok && RG[r].L == o && RG[r].G == g && RG[r].h <= p && p < RG[r].e) {
                        bs_range(ex, RG[r].lo, RG[r].hi);
                    }
                }
                for (int a = acc0[p]; a < acc0[p] + accn[p]; a++) {
                    if (AS[a].obj == o && AS[a].write) {
                        bs_range(lw, AS[a].lo, AS[a].hi);
                    }
                    if (AS[a].obj == g && AS[a].write) {
                        bs_range(gwp, AS[a].lo, AS[a].hi);
                    }
                }
                if (I[p].kind == K_CAL && I[p].tgt >= 0) {
                    for (int k = 0; k < gw; k++) {
                        gwp[k] |= gwr[g][(size_t)I[p].tgt * gw + k];
                    }
                }
                for (int k = 0; k < nw && ok; k++) {
                    u64 use = bn[k] & nd[k], acr = bn[k] & tn[k];
                    u64 hit = (use & gn[k]) | (lw[k] & ga[k]) | (gwp[k] & acr);
                    if (hit & ~ex[k]) {
                        ok = 0;
                    }
                }
            }
            free(gn);
            free(ga);
            free(tn);
            free(ex);
            free(lw);
            free(gwp);
            if (!ok) {
                continue;
            }
            ob[o].base = g;
            ob[o].off = 0;
            done = 1;
            hosted += w;
            char *h2 = xasprintf("%s%s%s in %s", hostlist, *hostlist ? ", " : "",
                                 strip_fn_prefix(v_table[ob[o].sym].name), v_table[ob[g].sym].name);
            free(hostlist);
            hostlist = h2;
        }
        if (!done) // __ovl, at the lowest word clear of what it clashes with
        {
            int off = 0;
            for (int moved = 1; moved;) {
                moved = 0;
                for (int j = 0; j < nt; j++) {
                    if (placed[j] && ob[tix[j]].base < 0 && clash[i * nt + j] &&
                        off < ob[tix[j]].off + ob[tix[j]].words && ob[tix[j]].off < off + w) {
                        off = ob[tix[j]].off + ob[tix[j]].words;
                        moved = 1;
                    }
                }
            }
            ob[o].base = -1;
            ob[o].off = off;
            sum_ovl += w;
            if (off + w > ovl_top) {
                ovl_top = off + w;
            }
        }
        placed[i] = 1;
    }
    for (int i = 0; i < nt; i++) {
        ord_t[i] = tix[i]; // the walker's order in the .asm
    }

    if (sum_ovl) {
        asm_after_prname(asm_file, ovl_put);
    }
    if (hosted) {
        asm_before_main(asm_file, host_put);
    }
    if (sum_ovl) {
        warn(MSG_INFO_OVL_TOTAL, ovl_top, sum_ovl);
    }
    if (hosted) {
        warn(MSG_INFO_OVL_HOST, hosted, hostlist);
    }
    (void)sum;

    free(hostlist);
    free(placed);
    free(ordi);
    free(ord_t);
    ord_t = NULL;
    for (int i = 0; i < nt; i++) {
        free(inuse[i]);
        free(across[i]);
        free(wrote[i]);
    }
    free(inuse);
    free(across);
    free(wrote);
    free(tix);
    free(clash);
    free(live_at);
    for (int o = 0; o < nob; o++) {
        free(gneed[o]);
        free(gup[o]);
        free(gwr[o]);
        free(gexit[o]);
        free(gck[o]);
        free(tneed[o]);
        free(tborn[o]);
    }
    free(gneed);
    free(gup);
    free(gwr);
    free(gexit);
    free(gck);
    free(tneed);
    free(tborn);
    free(pr0);
    free(prn);
    free(PR);
    free(flo);
    free(fhi);
    free(ent);
    free(acc0);
    free(accn);
    free(AS);
    free(retv);
    free(zsucc);
    free(nsucc);
    free(jmpl);
}
