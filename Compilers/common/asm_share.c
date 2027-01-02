// asm_share -- scalars whose lives never overlap share one data word. See asm_share.h.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <ctype.h>
#include <limits.h>
#include "asm_share.h"
#include "yanc_lang.h"
#include "xstr.h"
#include "shared_messages.h"

// ---- the words of a line -------------------------------------------------------
// Where each blank-separated word of text[0..end) starts (ts) and how long it
// is (tl), any number of them. Every pass reads its lines through here; the
// arrays are reused from line to line and grow. They held 8 words, and a line
// of seven labels and a jump lost the jump's target: the stack depths fell
// back to 128 for any loop of seven `else if` (#54).
typedef struct {
    int *ts, *tl, n, cap;
} toks;
static toks g_toks;

static void split_toks(toks *k, const char *text, int end) {
    k->n = 0;
    for (int p = 0; p < end;) {
        while (p < end && isspace((unsigned char)text[p])) {
            p++;
        }
        if (p >= end) {
            break;
        }
        if (k->n >= k->cap) { // ts and tl grow together
            int cap = k->cap;
            XGROW(k->ts, k->n, cap);
            XGROW(k->tl, k->n, k->cap);
        }
        k->ts[k->n] = p;
        while (p < end && !isspace((unsigned char)text[p])) {
            p++;
        }
        k->tl[k->n] = p - k->ts[k->n];
        k->n++;
    }
}

// ---- what each mnemonic does to its operand and to the flow -----------------
// A copy of seven columns of isa.tsv (mnemonic, operand class, effect on the
// word the operand names, flow, data stack, effect on the acc, I/O);
// Scripts/check_isa.py holds it to the table.

typedef struct {
    const char *mn, *cls, *opnd, *flow, *stk, *acc, *io;
} as_isa;

static const as_isa isa[] = {
    {"LOD", "data", "r", "-", "-", "w", "-"},
    {"P_LOD", "data", "r", "-", "push", "rw", "-"},
    {"LDI", "data", "base_r", "-", "-", "rw", "-"},
    {"ILI", "data", "base_r", "-", "-", "rw", "-"},
    {"SET", "data", "w", "-", "-", "r", "-"},
    {"SET_P", "data", "w", "-", "pop", "rw", "-"},
    {"STI", "data", "base_w", "-", "pop", "r", "-"},
    {"ISI", "data", "base_w", "-", "pop", "r", "-"},
    {"PSH", "none", "-", "-", "push", "r", "-"},
    {"POP", "none", "-", "-", "pop", "w", "-"},
    {"INN", "in", "-", "-", "-", "w", "in"},
    {"F_INN", "in", "-", "-", "-", "w", "in"},
    {"P_INN", "in", "-", "-", "push", "rw", "in"},
    {"PF_INN", "in", "-", "-", "push", "rw", "in"},
    {"OUT", "out", "-", "-", "-", "r", "out"},
    {"JMP", "code", "-", "jmp", "-", "-", "-"},
    {"JIZ", "code", "-", "cond", "-", "r", "-"},
    {"JNZ", "code", "-", "cond", "-", "r", "-"},
    {"CAL", "code", "-", "call", "-", "-", "-"},
    {"RET", "none", "-", "ret", "-", "-", "-"},
    {"TOM", "link", "-", "-", "-", "r", "-"},
    {"CAD", "link", "-", "-", "-", "w", "-"},
    {"ADD", "data", "r", "-", "-", "rw", "-"},
    {"S_ADD", "none", "-", "-", "pop", "rw", "-"},
    {"F_ADD", "data", "r", "-", "-", "rw", "-"},
    {"SF_ADD", "none", "-", "-", "pop", "rw", "-"},
    {"MLT", "data", "r", "-", "-", "rw", "-"},
    {"S_MLT", "none", "-", "-", "pop", "rw", "-"},
    {"F_MLT", "data", "r", "-", "-", "rw", "-"},
    {"SF_MLT", "none", "-", "-", "pop", "rw", "-"},
    {"DIV", "data", "r", "-", "-", "r", "-"},
    {"S_DIV", "none", "-", "-", "pop", "r", "-"},
    {"F_DIV", "data", "r", "-", "-", "r", "-"},
    {"SF_DIV", "none", "-", "-", "pop", "r", "-"},
    {"MOD", "data", "r", "-", "-", "r", "-"},
    {"S_MOD", "none", "-", "-", "pop", "r", "-"},
    {"SGN", "data", "r", "-", "-", "rw", "-"},
    {"S_SGN", "none", "-", "-", "pop", "rw", "-"},
    {"F_SGN", "data", "r", "-", "-", "rw", "-"},
    {"SF_SGN", "none", "-", "-", "pop", "rw", "-"},
    {"NEG", "none", "-", "-", "-", "rw", "-"},
    {"NEG_M", "data", "r", "-", "-", "w", "-"},
    {"P_NEG_M", "data", "r", "-", "push", "rw", "-"},
    {"F_NEG", "none", "-", "-", "-", "rw", "-"},
    {"F_NEG_M", "data", "r", "-", "-", "w", "-"},
    {"PF_NEG_M", "data", "r", "-", "push", "rw", "-"},
    {"ABS", "none", "-", "-", "-", "rw", "-"},
    {"ABS_M", "data", "r", "-", "-", "w", "-"},
    {"P_ABS_M", "data", "r", "-", "push", "rw", "-"},
    {"F_ABS", "none", "-", "-", "-", "rw", "-"},
    {"F_ABS_M", "data", "r", "-", "-", "w", "-"},
    {"PF_ABS_M", "data", "r", "-", "push", "rw", "-"},
    {"PST", "none", "-", "-", "-", "rw", "-"},
    {"PST_M", "data", "r", "-", "-", "w", "-"},
    {"P_PST_M", "data", "r", "-", "push", "rw", "-"},
    {"F_PST", "none", "-", "-", "-", "rw", "-"},
    {"F_PST_M", "data", "r", "-", "-", "w", "-"},
    {"PF_PST_M", "data", "r", "-", "push", "rw", "-"},
    {"NRM", "none", "-", "-", "-", "rw", "-"},
    {"NRM_M", "data", "r", "-", "-", "w", "-"},
    {"P_NRM_M", "data", "r", "-", "push", "rw", "-"},
    {"I2F", "none", "-", "-", "-", "rw", "-"},
    {"I2F_M", "data", "r", "-", "-", "w", "-"},
    {"P_I2F_M", "data", "r", "-", "push", "rw", "-"},
    {"F2I", "none", "-", "-", "-", "rw", "-"},
    {"F2I_M", "data", "r", "-", "-", "w", "-"},
    {"P_F2I_M", "data", "r", "-", "push", "rw", "-"},
    {"AND", "data", "r", "-", "-", "rw", "-"},
    {"S_AND", "none", "-", "-", "pop", "rw", "-"},
    {"ORR", "data", "r", "-", "-", "rw", "-"},
    {"S_ORR", "none", "-", "-", "pop", "rw", "-"},
    {"XOR", "data", "r", "-", "-", "rw", "-"},
    {"S_XOR", "none", "-", "-", "pop", "rw", "-"},
    {"INV", "none", "-", "-", "-", "rw", "-"},
    {"INV_M", "data", "r", "-", "-", "w", "-"},
    {"P_INV_M", "data", "r", "-", "push", "rw", "-"},
    {"LAN", "data", "r", "-", "-", "rw", "-"},
    {"S_LAN", "none", "-", "-", "pop", "rw", "-"},
    {"LOR", "data", "r", "-", "-", "rw", "-"},
    {"S_LOR", "none", "-", "-", "pop", "rw", "-"},
    {"LIN", "none", "-", "-", "-", "rw", "-"},
    {"LIN_M", "data", "r", "-", "-", "w", "-"},
    {"P_LIN_M", "data", "r", "-", "push", "rw", "-"},
    {"LES", "data", "r", "-", "-", "rw", "-"},
    {"S_LES", "none", "-", "-", "pop", "rw", "-"},
    {"F_LES", "data", "r", "-", "-", "rw", "-"},
    {"SF_LES", "none", "-", "-", "pop", "rw", "-"},
    {"GRE", "data", "r", "-", "-", "rw", "-"},
    {"S_GRE", "none", "-", "-", "pop", "rw", "-"},
    {"F_GRE", "data", "r", "-", "-", "rw", "-"},
    {"SF_GRE", "none", "-", "-", "pop", "rw", "-"},
    {"EQU", "data", "r", "-", "-", "rw", "-"},
    {"S_EQU", "none", "-", "-", "pop", "rw", "-"},
    {"SHL", "data", "r", "-", "-", "rw", "-"},
    {"S_SHL", "none", "-", "-", "pop", "rw", "-"},
    {"SHR", "data", "r", "-", "-", "rw", "-"},
    {"S_SHR", "none", "-", "-", "pop", "rw", "-"},
    {"SRS", "data", "r", "-", "-", "rw", "-"},
    {"S_SRS", "none", "-", "-", "pop", "rw", "-"},
    {"INC", "data", "rw", "-", "-", "w", "-"},
    {"P_INC", "data", "rw", "-", "push", "rw", "-"},
    {"NOP", "none", "-", "-", "-", "-", "-"},
    {"F_ROT", "none", "-", "-", "-", "rw", "-"},
    {"F_SU1", "data", "r", "-", "-", "rw", "-"},
    {"F_SU2", "data", "r", "-", "-", "rw", "-"},
    {"SF_SU1", "none", "-", "-", "pop", "rw", "-"},
    {"SF_SU2", "none", "-", "-", "pop", "rw", "-"},
    {"F_SCL", "data", "r", "-", "-", "rw", "-"},
    {"SF_SCL", "none", "-", "-", "pop", "rw", "-"},
    {"XPO", "none", "-", "-", "-", "rw", "-"},
    {"XPO_M", "data", "r", "-", "-", "w", "-"},
    {"LEA", "lea", "addr", "-", "-", "w", "-"},
    {"P_LEA", "lea", "addr", "-", "push", "rw", "-"},
    {"LOD_V", "offset", "r", "-", "-", "w", "-"},
    {"QUO", "none", "-", "-", "-", "w", "-"},
    {"REM", "none", "-", "-", "-", "w", "-"},
    {"F_QUO", "none", "-", "-", "-", "w", "-"},
    {"MLH", "data", "r", "-", "-", "rw", "-"},
    {"S_MLH", "none", "-", "-", "pop", "rw", "-"},
    {"BOT", "out", "-", "-", "pop", "r", "out"},
    {"BIN", "in", "-", "-", "pop", "rw", "in"},
    {"TMB", "link", "-", "-", "pop", "r", "-"},
    {"CDB", "link", "-", "-", "pop", "rw", "-"},
    {"P_LOD_V", "offset", "r", "-", "push", "rw", "-"},
    {"SET_V", "offset", "w", "-", "-", "r", "-"},
    {"ADD_V", "offset", "r", "-", "-", "rw", "-"},
    {"F_ADD_V", "offset", "r", "-", "-", "rw", "-"},
    {"MLT_V", "offset", "r", "-", "-", "rw", "-"},
    {"F_MLT_V", "offset", "r", "-", "-", "rw", "-"},
    {"LDI_V", "offset", "base_r", "-", "-", "rw", "-"},
    {"STI_V", "offset", "base_w", "-", "pop", "r", "-"},
};

#define N_ISA ((int)(sizeof(isa) / sizeof(isa[0])))

static int isa_find(const char *mn) {
    for (int i = 0; i < N_ISA; i++) {
        if (strcmp(isa[i].mn, mn) == 0) {
            return i;
        }
    }
    return -1;
}

int asm_is_mnemonic(const char *name) {
    return isa_find(name) >= 0;
}

int asm_writes_data(const char *mn) {
    int i = isa_find(mn);
    if (i < 0) {
        return 0;
    }
    const char *e = isa[i].opnd;
    return strcmp(e, "w") == 0 || strcmp(e, "rw") == 0 || strcmp(e, "base_w") == 0;
}

// ---- small growable tables ---------------------------------------------------

typedef struct {
    char **s;
    int n, cap;
} strtab;

static int st_find(strtab *t, const char *s) {
    for (int i = 0; i < t->n; i++) {
        if (strcmp(t->s[i], s) == 0) {
            return i;
        }
    }
    return -1;
}

static int st_add(strtab *t, const char *s) // index of s, added if new
{
    int i = st_find(t, s);
    if (i >= 0) {
        return i;
    }
    if (t->n == t->cap) {
        t->cap = t->cap ? 2 * t->cap : 64;
        t->s = xrealloc(t->s, t->cap * sizeof(char *));
    }
    t->s[t->n] = xstrdup(s);
    return t->n++;
}

static void st_free(strtab *t) {
    for (int i = 0; i < t->n; i++) {
        free(t->s[i]);
    }
    free(t->s);
}

// ---- one instruction ----------------------------------------------------------

typedef struct {
    int op;       // row of isa[]
    int name;     // data name it touches (-1: none, or a literal)
    int line;     // line of the file it sits on
    char *target; // label, for jmp / cond / call (NULL: none; the block is ins's)
    int nsucc, succ[2];
} as_ins;

// a token of a line, as a string: the block is reused by the next call, so a
// caller copies what it keeps (st_add does). A name has any length
static char *tok_b = NULL;
static size_t tok_cap = 0;
static char *tok_of(const char *s, int len) {
    if ((size_t)len + 1 > tok_cap) {
        tok_cap = 2 * ((size_t)len + 1);
        tok_b = xrealloc(tok_b, tok_cap);
    }
    memcpy(tok_b, s, (size_t)len);
    tok_b[len] = '\0';
    return tok_b;
}

static int is_literal(const char *s) {
    if (*s == '-' || *s == '+') {
        s++;
    }
    if (*s == '.') {
        s++;
    }
    return isdigit((unsigned char)*s);
}

// ---- bit sets -------------------------------------------------------------------

#define BS_TEST(b, i) (((b)[(i) >> 6] >> ((i) & 63)) & 1)
#define BS_SET(b, i) ((b)[(i) >> 6] |= (uint64_t)1 << ((i) & 63))

// ---- the pass -------------------------------------------------------------------

// the next line of f, newline included, of any length (a #arrayd line carries
// a whole array's initial values); NULL at the end. The caller frees it.
static char *read_line(FILE *f) {
    size_t cap = 256, len = 0;
    char *s = xmalloc(cap);
    int c;
    while ((c = fgetc(f)) != EOF) {
        if (len + 2 > cap) {
            cap *= 2;
            s = xrealloc(s, cap);
        }
        s[len++] = (char)c;
        if (c == '\n') {
            break;
        }
    }
    if (len == 0) {
        free(s);
        return NULL;
    }
    s[len] = 0;
    return s;
}

// a directive that declares an array: #array (zeros), #arrays (from a file),
// #arrayd (its values on the line), #arrayo (in another array's words, #234)
static int array_dir(const char *tok) {
    return strcmp(tok, "#array") == 0 || strcmp(tok, "#arrays") == 0 ||
           strcmp(tok, "#arrayd") == 0 || strcmp(tok, "#arrayo") == 0;
}

int asm_share(const char *asm_path) {
    // read the whole file, line by line ---------------------------------------

    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0};
    char *buf;
    while ((buf = read_line(f))) {
        if (lines.n == lines.cap) {
            lines.cap = lines.cap ? 2 * lines.cap : 1024;
            lines.s = xrealloc(lines.s, lines.cap * sizeof(char *));
        }
        lines.s[lines.n++] = buf;
    }
    fclose(f);

    strtab names = {0}, labels = {0};
    int *lab_at = NULL, lab_cap = 0;
    as_ins *ins = NULL;
    int n = 0, cap = 0;
    char *pinned = NULL;
    int pin_cap = 0;
    int itr = -1, saved = 0, ok = 1;

    // parse: labels, directives, instructions -----------------------------------

    for (int ln = 0; ln < lines.n && ok; ln++) {
        char *text = lines.s[ln];
        int end = (int)strlen(text);
        char *cm = strstr(text, "//");
        if (cm) {
            end = (int)(cm - text);
        }

        split_toks(&g_toks, text, end);
        int *ts = g_toks.ts, *tl = g_toks.tl, nt = g_toks.n;

        int t = 0;
        char *tok;
#define TOK(k) (tok = tok_of(text + ts[k], tl[k]))

        for (; t < nt && text[ts[t]] == '@'; t++) // labels point at the next instruction
        {
            tok = tok_of(text + ts[t] + 1, tl[t] - 1);
            int li = st_add(&labels, tok);
            if (li >= lab_cap) {
                lab_cap = 2 * li + 64;
                lab_at = xrealloc(lab_at, lab_cap * sizeof(int));
            }
            lab_at[li] = n;
        }
        if (t >= nt) {
            continue;
        }

        if (text[ts[t]] == '#') {
            TOK(t);
            if (strcmp(tok, "#ITRAD") == 0) {
                itr = n;
            }
            if (array_dir(tok) && t + 1 < nt) {
                int ni = st_add(&names, TOK(t + 1));
                if (ni >= pin_cap) {
                    int nc = 2 * ni + 64;
                    pinned = xrealloc(pinned, nc);
                    memset(pinned + pin_cap, 0, nc - pin_cap);
                    pin_cap = nc;
                }
                pinned[ni] = 1;
            }
            continue;
        }

        int op = isa_find(TOK(t));
        if (op < 0) {
            ok = 0;
            break;
        } // not ours to guess

        if (n == cap) {
            cap = cap ? 2 * cap : 1024;
            ins = xrealloc(ins, cap * sizeof(as_ins));
        }
        as_ins *x = &ins[n++];
        memset(x, 0, sizeof(*x));
        x->op = op;
        x->name = -1;
        x->line = ln;

        const char *cls = isa[op].cls;
        if (strcmp(cls, "code") == 0) {
            if (t + 1 >= nt) {
                ok = 0;
                break;
            }
            x->target = xasprintf("%.*s", tl[t + 1], text + ts[t + 1]);
        } else if (strcmp(cls, "data") == 0 || strcmp(cls, "offset") == 0 ||
                   strcmp(cls, "lea") == 0) {
            if (t + 1 >= nt) {
                ok = 0;
                break;
            }
            TOK(t + 1);
            if (!is_literal(tok)) {
                int ni = st_add(&names, tok);
                if (ni >= pin_cap) {
                    int nc = 2 * ni + 64;
                    pinned = xrealloc(pinned, nc);
                    memset(pinned + pin_cap, 0, nc - pin_cap);
                    pin_cap = nc;
                }
                x->name = ni;
                const char *e = isa[op].opnd;
                if (strcmp(cls, "data") != 0 ||
                    (strcmp(e, "r") != 0 && strcmp(e, "w") != 0 && strcmp(e, "rw") != 0)) {
                    pinned[ni] = 1; // touched through an address
                }
            }
        }
#undef TOK
    }

    int nn = names.n;
    if (!ok || n == 0 || nn < 2) {
        goto done;
    }

    // flow graph ---------------------------------------------------------------

    int *rets = xmalloc((n + 1) * sizeof(int)), nret = 0;
    for (int i = 0; i < n; i++) {
        if (strcmp(isa[ins[i].op].flow, "call") == 0 && i + 1 < n) {
            rets[nret++] = i + 1;
        }
    }

    for (int i = 0; i < n && ok; i++) {
        const char *fl = isa[ins[i].op].flow;
        as_ins *x = &ins[i];
        int tgt = -1;
        if (x->target) {
            int li = st_find(&labels, x->target);
            if (li < 0) {
                ok = 0;
                break;
            }
            tgt = lab_at[li];
        }
        if (strcmp(fl, "jmp") == 0 || strcmp(fl, "call") == 0) {
            x->succ[0] = tgt;
            x->nsucc = 1;
        } else if (strcmp(fl, "cond") == 0) {
            x->succ[0] = tgt;
            x->succ[1] = i + 1;
            x->nsucc = 2;
        } else if (strcmp(fl, "ret") == 0) {
            x->nsucc = -1; // every return site, below
        } else {
            x->succ[0] = i + 1;
            x->nsucc = 1;
        }
    }
    if (!ok) {
        free(rets);
        goto done;
    }

    // liveness, iterated to a fixed point -------------------------------------------

    int W = (nn + 63) / 64;
    uint64_t *lin = xcalloc((size_t)n * W, sizeof(uint64_t));
    uint64_t *lout = xcalloc((size_t)n * W, sizeof(uint64_t));
    uint64_t *tmp = xmalloc(W * sizeof(uint64_t));

    for (int changed = 1; changed;) {
        changed = 0;
        for (int i = n - 1; i >= 0; i--) {
            as_ins *x = &ins[i];
            memset(tmp, 0, W * sizeof(uint64_t));
            int ns = x->nsucc < 0 ? nret : x->nsucc;
            for (int k = 0; k < ns; k++) {
                int s = x->nsucc < 0 ? rets[k] : x->succ[k];
                if (s < 0 || s >= n) {
                    continue;
                }
                for (int w = 0; w < W; w++) {
                    tmp[w] |= lin[(size_t)s * W + w];
                }
            }
            if (itr >= 0 && itr < n) {
                for (int w = 0; w < W; w++) {
                    tmp[w] |= lin[(size_t)itr * W + w];
                }
            }

            uint64_t *o = &lout[(size_t)i * W], *li = &lin[(size_t)i * W];
            if (memcmp(o, tmp, W * sizeof(uint64_t))) {
                memcpy(o, tmp, W * sizeof(uint64_t));
                changed = 1;
            }

            // live in = use | (live out - def); an INC (rw) reads its word first,
            // so for liveness it is a use
            const char *e = isa[x->op].opnd;
            int def = x->name >= 0 && strcmp(isa[x->op].cls, "data") == 0 && strcmp(e, "w") == 0;
            for (int w = 0; w < W; w++) {
                uint64_t v = tmp[w];
                if (def && (x->name >> 6) == w) {
                    v &= ~((uint64_t)1 << (x->name & 63));
                }
                if (!def && x->name >= 0 && (x->name >> 6) == w) {
                    v |= (uint64_t)1 << (x->name & 63);
                }
                if (li[w] != v) {
                    li[w] = v;
                    changed = 1;
                }
            }
        }
    }

    // interference: a write clobbers everything still alive after it, and the
    // names read before any write all need their own initial value -------------

    uint64_t *adj = xcalloc((size_t)nn * W, sizeof(uint64_t));
    for (int i = 0; i < n; i++) {
        as_ins *x = &ins[i];
        const char *e = isa[x->op].opnd; // an INC (rw) writes its word too
        if (!(x->name >= 0 && strcmp(isa[x->op].cls, "data") == 0 &&
              (strcmp(e, "w") == 0 || strcmp(e, "rw") == 0))) {
            continue;
        }
        int d = x->name;
        for (int v = 0; v < nn; v++) {
            if (v != d && BS_TEST(&lout[(size_t)i * W], v)) {
                BS_SET(&adj[(size_t)d * W], v);
                BS_SET(&adj[(size_t)v * W], d);
            }
        }
    }
    for (int a = 0; a < nn; a++) {
        for (int b = 0; b < nn; b++) {
            if (a != b && BS_TEST(lin, a) && BS_TEST(lin, b)) {
                BS_SET(&adj[(size_t)a * W], b);
            }
        }
    }

    // first appearance order, for a stable choice of the name a group keeps
    int *order = xmalloc(nn * sizeof(int)), no = 0;
    char *seen = xcalloc(nn, 1);
    for (int i = 0; i < n; i++) {
        if (ins[i].name >= 0 && !seen[ins[i].name]) {
            seen[ins[i].name] = 1;
            order[no++] = ins[i].name;
        }
    }

    // greedy colouring, most-constrained first --------------------------------------

    int *deg = xcalloc(nn, sizeof(int)), *color = xmalloc(nn * sizeof(int));
    for (int v = 0; v < nn; v++) {
        color[v] = -1;
        for (int u = 0; u < nn; u++) {
            deg[v] += BS_TEST(&adj[(size_t)v * W], u);
        }
    }

    int *byd = xmalloc(no * sizeof(int));
    memcpy(byd, order, no * sizeof(int));
    for (int a = 1; a < no; a++) // stable insertion sort on degree
    {
        int v = byd[a], b = a - 1;
        while (b >= 0 && deg[byd[b]] < deg[v]) {
            byd[b + 1] = byd[b];
            b--;
        }
        byd[b + 1] = v;
    }

    int ncol = 0, ncand = 0;
    char *used = xcalloc(nn + 1, 1);
    for (int k = 0; k < no; k++) {
        int v = byd[k];
        if (pinned[v]) {
            continue;
        }
        ncand++;
        memset(used, 0, nn + 1);
        for (int u = 0; u < nn; u++) {
            if (color[u] >= 0 && BS_TEST(&adj[(size_t)v * W], u)) {
                used[color[u]] = 1;
            }
        }
        int c = 0;
        while (used[c]) {
            c++;
        }
        color[v] = c;
        if (c + 1 > ncol) {
            ncol = c + 1;
        }
    }

    // the name each group keeps: the one read before any write, else the first seen
    int *keep = xmalloc((ncol + 1) * sizeof(int));
    for (int c = 0; c < ncol; c++) {
        keep[c] = -1;
    }
    for (int k = 0; k < no; k++) {
        int v = order[k];
        if (color[v] >= 0 && BS_TEST(lin, v)) {
            keep[color[v]] = v;
        }
    }
    for (int k = 0; k < no; k++) {
        int v = order[k];
        if (color[v] >= 0 && keep[color[v]] < 0) {
            keep[color[v]] = v;
        }
    }

    saved = ncand - ncol;

    // rewrite: one "#SHARE <name> <home>" per name that lives in another's
    // word, ahead of the first instruction after NOP; the code keeps every
    // name, so the listing and the waveform still show each variable ---------

    if (saved > 0) {
        int at = n > 1 ? ins[1].line : lines.n;
        f = fopen(asm_path, "w");
        if (!f) {
            saved = -1;
        } else {
            for (int ln = 0; ln < lines.n; ln++) {
                if (ln == at) {
                    for (int q = 0; q < no; q++) {
                        int v = order[q];
                        if (color[v] >= 0 && keep[color[v]] != v) {
                            fprintf(f, "#SHARE %s %s\n", names.s[v], names.s[keep[color[v]]]);
                        }
                    }
                }
                fputs(lines.s[ln], f);
            }
            fclose(f);
            printf(MSG_INFO_SHARED_WORDS, ncand, ncol, saved);
        }
    }

    free(used);
    free(keep);
    free(byd);
    free(deg);
    free(color);
    free(seen);
    free(order);
    free(adj);
    free(tmp);
    free(lout);
    free(lin);
    free(rets);

done:
    for (int i = 0; i < n; i++) {
        free(ins[i].target);
    }
    free(ins);
    free(lab_at);
    free(pinned);
    st_free(&names);
    st_free(&labels);
    st_free(&lines);
    return saved;
}

// ---- asm_reach: drop the code no path from the entry gets to ---------------------
// See asm_share.h. One record per line of the file, one per instruction.

enum { RL_OTHER, RL_INS, RL_IFLIVE, RL_ENDLIVE, RL_ARRAY, RL_LKSYNC };

typedef struct {
    int kind;       // RL_*
    int ins;        // RL_INS: its index; any other line: the next instruction's
    int lab0, nlab; // its labels: lab_of[lab0 .. lab0+nlab-1]
    int rest;       // offset where the text after the labels starts
    int name;       // RL_ARRAY: the array it declares; RL_LKSYNC: the link
    int base;       // RL_ARRAY of an #arrayo: the array whose words it takes (-1: none)
} rl_line;

typedef struct {
    int op, name; // row of isa[] (-1: unknown), data name (-1: none)
    int target;   // label index of a jump or call (-1: none)
    int region;   // the #IFLIVE block it sits in (-1: none)
    int link;     // TOM k / CAD k: k (-1: not a link instruction)
} rl_ins;

static void *grow(void *p, int *cap, int need, size_t sz) // room for index `need`
{
    if (need < *cap) {
        return p;
    }
    int nc = *cap ? *cap : 64;
    while (nc <= need) {
        nc *= 2;
    }
    p = xrealloc(p, nc * sz);
    *cap = nc;
    return p;
}

static int lab_add(strtab *labels, int **at, int *cap, const char *s) {
    int li = st_add(labels, s);
    if (li >= *cap) {
        int old = *cap;
        *at = grow(*at, cap, li, sizeof(int));
        for (int k = old; k < *cap; k++) {
            (*at)[k] = -1; // -1: not defined (yet)
        }
    }
    return li;
}

static void read_lines(FILE *f, strtab *t) {
    char *buf;
    while ((buf = read_line(f))) {
        if (t->n == t->cap) {
            t->cap = t->cap ? 2 * t->cap : 1024;
            t->s = xrealloc(t->s, t->cap * sizeof(char *));
        }
        t->s[t->n++] = buf;
    }
}

int asm_reach(const char *asm_path, const char *pc_path, int keep_lines) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0};
    read_lines(f, &lines);
    fclose(f);

    strtab labels = {0}, names = {0}, pc = {0};
    int *lab_at = NULL, lab_cap = 0;            // label -> instruction it points at
    int *lab_of = NULL, lof_n = 0, lof_cap = 0; // the labels of every line, in order
    int *reg_lab0 = NULL, *reg_nlab = NULL, nreg = 0, reg_cap = 0,
        reg_cap2 = 0;                         // #IFLIVE block -> its labels:
    int *reg_lab = NULL, nrl = 0, rl_cap = 0; //   reg_lab[reg_lab0[r] ..], reg_nlab[r] of them
    int *roots = NULL, nroot = 0, root_cap = 0;
    rl_line *L = xcalloc(lines.n + 1, sizeof(rl_line));
    rl_ins *ins = NULL;
    int n = 0, cap = 0;
    int ok = 1, region = -1, markers = 0, removed = 0;
    char *live = NULL, *used = NULL, *needed = NULL;
    int *work = NULL, *next_live = NULL, *carry = NULL;

    // parse ----------------------------------------------------------------------

    for (int ln = 0; ln < lines.n; ln++) {
        char *text = lines.s[ln];
        int end = (int)strlen(text);
        char *cm = strstr(text, "//");
        if (cm) {
            end = (int)(cm - text);
        }

        int ts[256], tl[256], nt = 0; // #IFLIVE may list many labels
        for (int p = 0; p < end && nt < 256;) {
            while (p < end && isspace((unsigned char)text[p])) {
                p++;
            }
            if (p >= end) {
                break;
            }
            ts[nt] = p;
            while (p < end && !isspace((unsigned char)text[p])) {
                p++;
            }
            tl[nt] = p - ts[nt];
            nt++;
        }

        char *tok;
#define TOK(k) (tok = tok_of(text + ts[k], tl[k]))

        rl_line *l = &L[ln];
        l->kind = RL_OTHER;
        l->lab0 = lof_n;
        l->name = -1;
        l->base = -1;
        int t = 0;
        for (; t < nt && text[ts[t]] == '@'; t++) // labels point at the next instruction
        {
            tok = tok_of(text + ts[t] + 1, tl[t] - 1);
            int li = lab_add(&labels, &lab_at, &lab_cap, tok);
            lab_at[li] = n;
            lab_of = grow(lab_of, &lof_cap, lof_n, sizeof(int));
            lab_of[lof_n++] = li;
            l->nlab++;
        }
        l->rest = t > 0 ? ts[t - 1] + tl[t - 1] : 0;
        l->ins = n;
        if (t >= nt) {
            continue;
        }

        if (text[ts[t]] == '#') {
            TOK(t);
            if (strcmp(tok, "#ITRAD") == 0 || strcmp(tok, "#TOAQUI") == 0) {
                roots = grow(roots, &root_cap, nroot, sizeof(int));
                roots[nroot++] = n; // the interrupt, and the marked address
            } else if (strcmp(tok, "#IFLIVE") == 0) {
                markers = 1;
                l->kind = RL_IFLIVE;
                if (region >= 0 || t + 1 >= nt) {
                    ok = 0;
                    continue;
                }
                reg_lab0 = grow(reg_lab0, &reg_cap, nreg, sizeof(int));
                reg_nlab = grow(reg_nlab, &reg_cap2, nreg, sizeof(int));
                reg_lab0[nreg] = nrl;
                reg_nlab[nreg] = 0;
                for (int k = t + 1; k < nt; k++) // the block stays if ANY of them is reached
                {
                    int li = lab_add(&labels, &lab_at, &lab_cap, TOK(k));
                    reg_lab = grow(reg_lab, &rl_cap, nrl, sizeof(int));
                    reg_lab[nrl++] = li;
                    reg_nlab[nreg]++;
                }
                region = nreg++;
            } else if (strcmp(tok, "#ENDLIVE") == 0) {
                markers = 1;
                l->kind = RL_ENDLIVE;
                if (region < 0) {
                    ok = 0;
                }
                region = -1;
            } else if (strcmp(tok, "#LKSYNC") == 0 && t + 1 < nt) {
                l->kind = RL_LKSYNC; // goes when no TOM/CAD on the link is kept
                l->name = atoi(TOK(t + 1));
            } else if (array_dir(tok) && t + 1 < nt) {
                l->kind = RL_ARRAY;
                if (strcmp(tok, "#arrayo") == 0 && t + 4 < nt) {
                    l->base = st_add(&names, TOK(t + 4));
                }
                l->name = st_add(&names, TOK(t + 1));
            }
            continue;
        }

        ins = grow(ins, &cap, n, sizeof(rl_ins));
        rl_ins *x = &ins[n++];
        x->op = isa_find(TOK(t));
        x->name = -1;
        x->target = -1;
        x->region = region;
        x->link = -1;
        l->kind = RL_INS;
        if (x->op < 0) {
            ok = 0;
            continue;
        } // not ours to guess

        const char *cls = isa[x->op].cls;
        if (strcmp(cls, "code") == 0) {
            if (t + 1 >= nt) {
                ok = 0;
                continue;
            }
            x->target = lab_add(&labels, &lab_at, &lab_cap, TOK(t + 1));
        } else if ((strcmp(cls, "data") == 0 || strcmp(cls, "offset") == 0 ||
                    strcmp(cls, "lea") == 0) &&
                   t + 1 < nt) {
            if (!is_literal(TOK(t + 1))) {
                x->name = st_add(&names, tok);
            }
        } else if (strcmp(cls, "link") == 0 && t + 1 < nt) {
            x->link = atoi(TOK(t + 1));
        }
        if (region >= 0 && strcmp(isa[x->op].flow, "-") != 0) {
            ok = 0; // a block is straight-line code
        }
#undef TOK
    }
    if (region >= 0) {
        ok = 0;
    }
    for (int i = 0; i < n && ok; i++) {
        if (ins[i].target >= 0 && lab_at[ins[i].target] < 0) {
            ok = 0; // a jump to a label that is not there
        }
    }

    // the map the waveform reads: one line per instruction of the program part
    if (pc_path && (f = fopen(pc_path, "r"))) {
        read_lines(f, &pc);
        fclose(f);
        if (pc.n > n) {
            ok = 0; // not the map of this file
        }
    }

    // a JMP, JIZ or JNZ to an unconditional JMP goes straight to where that one goes
    // (not through one that #ITRAD or #TOAQUI marks, whose address the hardware
    // compares): the JMP in between may then be reached by nothing, or jump to
    // the instruction that follows it, and leave below
    char *thr = xcalloc(n + 1, 1), *rootm = xcalloc(n + 1, 1);
    for (int r = 0; r < nroot; r++) {
        if (roots[r] >= 0 && roots[r] < n) {
            rootm[roots[r]] = 1;
        }
    }
    for (int i = 0; i < n && ok; i++) {
        const char *fl = isa[ins[i].op].flow;
        if (strcmp(fl, "jmp") != 0 && strcmp(fl, "cond") != 0) {
            continue;
        }
        int t = ins[i].target;
        for (int hops = 0; hops < n; hops++) // a cycle of JMPs ends here too
        {
            int at = lab_at[t];
            if (at < 0 || at >= n || rootm[at] || strcmp(isa[ins[at].op].flow, "jmp") != 0 ||
                ins[at].target == t) {
                break; // not a JMP, or one to itself (@fim)
            }
            t = ins[at].target;
        }
        if (t != ins[i].target) {
            ins[i].target = t;
            thr[i] = 1;
        }
    }

    // reach: from the entry, the interrupt, #TOAQUI and @fim ------------------------

    live = xcalloc(n + 1, 1);
    used = xcalloc(names.n + 1, 1);
    work = xmalloc((n + 1) * sizeof(int));
    int nw = 0, fim = st_find(&labels, "fim");
#define VISIT(k)                                                                                   \
    do {                                                                                           \
        int k_ = (k);                                                                              \
        if (k_ >= 0 && k_ < n && !live[k_]) {                                                      \
            live[k_] = 1;                                                                          \
            work[nw++] = k_;                                                                       \
        }                                                                                          \
    } while (0)
    if (ok) {
        VISIT(0);
        for (int r = 0; r < nroot; r++) {
            VISIT(roots[r]);
        }
        if (fim >= 0) {
            VISIT(lab_at[fim]);
        }
        while (nw > 0) {
            int i = work[--nw];
            const char *fl = isa[ins[i].op].flow;
            int tg = ins[i].target >= 0 ? lab_at[ins[i].target] : -1;
            if (strcmp(fl, "jmp") == 0) {
                VISIT(tg);
            } else if (strcmp(fl, "cond") == 0 || strcmp(fl, "call") == 0) {
                VISIT(tg);
                VISIT(i + 1);
            } else if (strcmp(fl, "ret") != 0) {
                VISIT(i + 1);
            }
        }
        for (int i = 0; i < n; i++) // a block none of whose labels is reached goes too
        {
            int r = ins[i].region, reached = 0;
            if (r < 0) {
                continue;
            }
            for (int k = 0; k < reg_nlab[r] && !reached; k++) {
                int at = lab_at[reg_lab[reg_lab0[r] + k]];
                reached = at >= 0 && at < n && live[at];
            }
            if (!reached) {
                live[i] = 0;
            }
        }
    }
#undef VISIT

    // a JMP to the instruction that follows it anyway goes too (a break at the
    // end of a loop body, an if whose else is empty), until none is left; not
    // one that #ITRAD or #TOAQUI marks, whose address the hardware compares
    int jumps = 0;
    next_live = xmalloc((n + 1) * sizeof(int));
    for (int changed = ok; changed;) {
        changed = 0;
        next_live[n] = -1;
        for (int i = n - 1; i >= 0; i--) {
            next_live[i] = live[i] ? i : next_live[i + 1];
        }
        for (int i = 0; i < n; i++) {
            if (!live[i] || strcmp(isa[ins[i].op].flow, "jmp") != 0) {
                continue;
            }
            int at = lab_at[ins[i].target], root = 0;
            for (int r = 0; r < nroot && !root; r++) {
                root = roots[r] == i;
            }
            if (root || at <= i || at > n || next_live[at] < 0 ||
                next_live[at] != next_live[i + 1]) {
                continue;
            }
            live[i] = 0;
            jumps++;
            changed = 1;
            next_live[i] = next_live[i + 1];
        }
    }

    // every label a kept jump needs keeps an instruction to sit on
    needed = xcalloc(labels.n + 1, 1);
    next_live[n] = -1;
    for (int i = n - 1; i >= 0; i--) {
        next_live[i] = live[i] ? i : next_live[i + 1];
    }
    for (int i = 0; i < n; i++) {
        if (live[i] && ins[i].target >= 0) {
            needed[ins[i].target] = 1;
        }
    }
    if (fim >= 0) {
        needed[fim] = 1;
    }
    for (int li = 0; li < labels.n && ok; li++) {
        if (needed[li] && lab_at[li] >= 0 && lab_at[li] < n && next_live[lab_at[li]] < 0) {
            ok = 0;
        }
    }
    if (!ok) {
        memset(live, 1, n);
        memset(thr, 0, n);
        jumps = 0;
    } // anything unclear: keep every instruction
    int threads = 0;
    for (int i = 0; i < n; i++) {
        threads += live[i] && thr[i];
    }

    for (int i = 0; i < n; i++) {
        if (live[i] && ins[i].name >= 0) {
            used[ins[i].name] = 1;
        }
    }
    // an #arrayo that stays keeps the array whose words it takes (__ovl, #234)
    for (int ln = 0; ln < lines.n; ln++) {
        if (L[ln].kind == RL_ARRAY && L[ln].base >= 0 && used[L[ln].name]) {
            used[L[ln].base] = 1;
        }
    }
    int dead = 0, arrays_gone = 0;
    for (int i = 0; i < n; i++) {
        dead += !live[i];
    }
    for (int ln = 0; ln < lines.n && ok; ln++) {
        if (L[ln].kind == RL_ARRAY && !used[L[ln].name]) {
            arrays_gone++;
        }
    }
    // a #LKSYNC k whose link lost every TOM k / CAD k: asmcomp refuses a
    // #LKSYNC with no instruction on the link (a function never called that
    // reads the keyboard, as <iostream>'s, made a program with cout alone fail)
    for (int ln = 0; ln < lines.n && ok; ln++) {
        if (L[ln].kind == RL_LKSYNC) {
            int kept = 0;
            for (int i = 0; i < n && !kept; i++) {
                kept = live[i] && ins[i].link == L[ln].name;
            }
            if (!kept) {
                L[ln].name = -1;
                arrays_gone++;
            } // -1: drop the line
        }
    }
    if (dead == 0 && arrays_gone == 0 && !markers && !threads) {
        goto done;
    }

    // rewrite: dead lines, the arrays only they used and the #IFLIVE/#ENDLIVE
    // markers leave; a label a kept jump needs moves to the next kept instruction

    f = fopen(asm_path, "w");
    if (!f) {
        removed = -1;
        goto done;
    }
    carry = xmalloc((lof_n + 1) * sizeof(int));
    int nc = 0;
    for (int ln = 0; ln < lines.n; ln++) {
        rl_line *l = &L[ln];
        char *text = lines.s[ln];
        int drop = (l->kind == RL_INS && !live[l->ins]) || l->kind == RL_IFLIVE ||
                   l->kind == RL_ENDLIVE || (l->kind == RL_ARRAY && ok && !used[l->name]) ||
                   (l->kind == RL_LKSYNC && ok && l->name < 0);
        int move = drop || (l->kind != RL_INS && l->nlab > 0 && l->ins < n && !live[l->ins]);
        if (move) {
            for (int k = 0; k < l->nlab; k++) {
                int li = lab_of[l->lab0 + k];
                if (needed[li] || (l->ins < n && live[l->ins])) {
                    carry[nc++] = li;
                }
            }
        }
        if (drop) {
            if (keep_lines) {
                fputs("\n", f);
            }
            continue;
        }
        if (move) {
            const char *r = text + l->rest;
            while (*r == ' ' || *r == '\t') {
                r++;
            }
            if (*r != '\n' && *r != '\r' && *r != 0) {
                fputs(r, f); // else the line only held labels
            } else if (keep_lines) {
                fputs("\n", f);
            }
            continue;
        }
        if (l->kind == RL_INS && nc > 0) {
            for (int k = 0; k < nc; k++) // not one the line has already (@fim twice)
            {
                int dup = 0;
                for (int j = 0; j < l->nlab && !dup; j++) {
                    dup = lab_of[l->lab0 + j] == carry[k];
                }
                for (int j = 0; j < k && !dup; j++) {
                    dup = carry[j] == carry[k];
                }
                if (!dup) {
                    fprintf(f, "@%s ", labels.s[carry[k]]);
                }
            }
            nc = 0;
        }
        if (l->kind == RL_INS && thr[l->ins]) { // a threaded jump: its new target
            fprintf(f, "%.*s%s%s %s\n", l->rest, text, l->rest ? " " : "", isa[ins[l->ins].op].mn,
                    labels.s[ins[l->ins].target]);
        } else {
            fputs(text, f);
        }
    }
    fclose(f);

    if (pc.n > 0 && dead > 0) {
        f = fopen(pc_path, "w");
        if (!f) {
            removed = -1;
            goto done;
        }
        for (int i = 0; i < pc.n; i++) {
            if (live[i]) {
                fputs(pc.s[i], f);
            } else {
                removed++;
            }
        }
        fclose(f);
    }
    if (dead > jumps) {
        printf(MSG_INFO_UNREACHABLE, dead - jumps);
    }
    if (jumps > 0) {
        printf(MSG_INFO_NEXT_JUMPS, jumps);
    }

done:
    free(thr);
    free(rootm);
    free(carry);
    free(needed);
    free(next_live);
    free(work);
    free(used);
    free(live);
    free(L);
    free(ins);
    free(lab_at);
    free(lab_of);
    free(reg_lab);
    free(reg_lab0);
    free(reg_nlab);
    free(roots);
    st_free(&labels);
    st_free(&names);
    st_free(&lines);
    st_free(&pc);
    return removed;
}

// ---- asm_divseq: every division becomes `<div> x; NOP...; <read>` -------------------
// See asm_share.h.

const char *asm_div_read(const char *mn) {
    if (strcmp(mn, "DIV") == 0 || strcmp(mn, "S_DIV") == 0) {
        return "QUO";
    }
    if (strcmp(mn, "MOD") == 0 || strcmp(mn, "S_MOD") == 0) {
        return "REM";
    }
    if (strcmp(mn, "F_DIV") == 0 || strcmp(mn, "SF_DIV") == 0) {
        return "F_QUO";
    }
    return NULL;
}

int asm_div_kind(const char *mn) {
    const char *rd = asm_div_read(mn);
    return !rd ? 0 : strcmp(rd, "F_QUO") == 0 ? 2 : 1;
}

static int div_shared = 0; // the program has both: F_DIV runs in the integer array

void asm_div_program(int has_int, int has_flt) {
    div_shared = has_int && has_flt;
}

int asm_div_words(const char *mn) {
    int k = asm_div_kind(mn);
    if (k == 0) {
        return 0;
    }
    return (k == 2 && !div_shared) ? ASM_DIV_WORDS_FLT : ASM_DIV_WORDS_INT;
}

// The divider carries its division to the end on its own, and the division
// keeps the accumulator (#113): between it and its read any instruction may
// run that lets the read come on time and read the right divider. Not a jump
// or a call (the read would not follow), not TOM, CAD or a burst (they wait
// in place, and the result would pass, #242, #260, #262: TMB and CDB are of
// the link class), and not a division or a read.
int asm_div_slot(const char *mn) {
    int i = isa_find(mn);
    if (i < 0) {
        return 0;
    }
    return strcmp(isa[i].flow, "-") == 0 && strcmp(isa[i].cls, "link") != 0 && !asm_div_kind(mn) &&
           strcmp(isa[i].mn, "QUO") != 0 && strcmp(isa[i].mn, "REM") != 0 &&
           strcmp(isa[i].mn, "F_QUO") != 0 && strcmp(isa[i].mn, "BOT") != 0 &&
           strcmp(isa[i].mn, "BIN") != 0;
}

// the mnemonic of a line, after its labels ("" if the line holds no instruction)
static void line_mnemonic(const char *text, char *mn, size_t cap) {
    const char *p = text;
    const char *end = strstr(text, "//");
    if (!end) {
        end = text + strlen(text);
    }
    mn[0] = 0;
    for (;;) {
        while (p < end && isspace((unsigned char)*p)) {
            p++;
        }
        if (p >= end) {
            return;
        }
        const char *t = p;
        while (p < end && !isspace((unsigned char)*p)) {
            p++;
        }
        if (*t == '@') {
            continue; // a label: the instruction follows
        }
        if (*t == '#') {
            return; // a directive
        }
        snprintf(mn, cap, "%.*s", (int)(p - t), t);
        return;
    }
}

int asm_divseq(const char *asm_path, const char *pc_path) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, pc = {0};
    read_lines(f, &lines);
    fclose(f);
    if (pc_path && (f = fopen(pc_path, "r"))) {
        read_lines(f, &pc);
        fclose(f);
    }

    // the instruction each line holds (-1: none), and which divisions to expand
    int *ins_of = xmalloc((lines.n + 1) * sizeof(int));
    char (*mn)[32] = xmalloc((lines.n + 1) * sizeof(*mn));
    int n = 0, has_int = 0, has_flt = 0;
    for (int ln = 0; ln < lines.n; ln++) {
        line_mnemonic(lines.s[ln], mn[ln], sizeof(mn[ln]));
        ins_of[ln] = mn[ln][0] ? n++ : -1;
        int k = mn[ln][0] ? asm_div_kind(mn[ln]) : 0;
        if (k == 1) {
            has_int = 1;
        }
        if (k == 2) {
            has_flt = 1;
        }
    }
    asm_div_program(has_int, has_flt); // with both, F_DIV takes the integer's words
    char *expand = xcalloc(n + 1, 1);  // per instruction: the words of its sequence (0: leave it)
    int added = 0, added_pc = 0, ndiv = 0;
    for (int ln = 0; ln < lines.n; ln++) {
        const char *rd = ins_of[ln] >= 0 ? asm_div_read(mn[ln]) : NULL;
        if (!rd) {
            continue;
        }
        int w = asm_div_words(mn[ln]), k = 1,
            l = ln; // already followed by its slots and its read: leave it
        for (; k < w; k++) {
            for (l++; l < lines.n && ins_of[l] < 0; l++)
                ;
            if (l >= lines.n || (k < w - 1 ? !asm_div_slot(mn[l]) : strcmp(mn[l], rd) != 0)) {
                break;
            }
        }
        if (k == w) {
            continue;
        }
        expand[ins_of[ln]] = (char)w;
        ndiv++;
        added += w - 1;
        if (ins_of[ln] < pc.n) {
            added_pc += w - 1;
        }
    }
    if (added == 0) {
        goto done;
    }

    f = fopen(asm_path, "w");
    if (!f) {
        added_pc = -1;
        goto done;
    }
    for (int ln = 0; ln < lines.n; ln++) {
        const char *text = lines.s[ln];
        fputs(text, f);
        if (ins_of[ln] < 0 || !expand[ins_of[ln]]) {
            continue;
        }
        size_t k = strlen(text);
        if (k == 0 || text[k - 1] != '\n') {
            fputc('\n', f);
        }
        for (int w = 2; w < expand[ins_of[ln]]; w++) {
            fputs("NOP\n", f);
        }
        fprintf(f, "%s\n", asm_div_read(mn[ln]));
    }
    fclose(f);

    if (pc.n > 0 && added_pc > 0) // the source line of a division, once per new word
    {
        f = fopen(pc_path, "w");
        if (!f) {
            added_pc = -1;
            goto done;
        }
        for (int i = 0; i < pc.n; i++) {
            fputs(pc.s[i], f);
            for (int w = 1; w < expand[i]; w++) {
                fputs(pc.s[i], f);
            }
        }
        fclose(f);
    }
    printf(MSG_INFO_DIV_WORDS, ndiv, ASM_DIV_WORDS_INT, asm_div_words("F_DIV"), added);

done:
    free(expand);
    free(mn);
    free(ins_of);
    st_free(&lines);
    st_free(&pc);
    return added_pc;
}

// ---- asm_normnop: a NOP between a normalised operation and a JIZ/JNZ/LDI/ILI --------
// See asm_share.h. The mnemonics whose ALU operation goes through the
// normaliser: the instr_dec.sv rows with ALU operation 3, 5, 7, 25, 26, 47 or
// 48, and their aliases (Scripts/check_isa.py holds the list to the decoder).
// F_ROT (46) is not one: its result skips the normaliser (#159, ula.sv is_norm).
// A float division goes through it at F_QUO, which reads the quotient: F_DIV
// and SF_DIV only start it (#113).

static const char *norm_mn[] = {"F_INN", "PF_INN", "F_ADD",  "F_ADD_V", "SF_ADD",  "F_SU1",
                                "F_SU2", "SF_SU1", "SF_SU2", "F_MLT",   "F_MLT_V", "SF_MLT",
                                "F_QUO", "I2F",    "I2F_M",  "P_I2F_M", NULL};

int asm_is_norm(const char *mn) {
    for (int i = 0; norm_mn[i]; i++) {
        if (strcmp(mn, norm_mn[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

// the instructions that read the ALU output before the normaliser
static int reads_fast(const char *mn) {
    return strcmp(mn, "JIZ") == 0 || strcmp(mn, "JNZ") == 0 || strcmp(mn, "LDI") == 0 ||
           strcmp(mn, "LDI_V") == 0 || strcmp(mn, "ILI") == 0;
}

// ---- the pipeline options (#PIPELN, #237, #240) --------------------------------
// #PIPELN n asks for a deeper pipeline (docs/directives.md,
// docs/design/pipeline.md); n adds up the options the program wants:
//   1  a JIZ/JNZ tests a short signal of the instruction before it when that
//      is a load (the OR of its operand) or a compare (its bit), and an
//      LDI/ILI index comes from a load's operand or from the adder; after any
//      other producer they read the registered acc, so the instruction right
//      before them must not write the acc: a NOP goes there;
//   2  the integer multiplier's operands registered: the cycle after an MLT
//      gives its product, whatever instruction is in it (the slot,
//      asm_mltslot);
//   4  the float normaliser's inputs registered: the cycle after an
//      instruction whose result goes through the normaliser (nslot below)
//      gives that result, a slot as the MLT's.

// the options the program asks for with #PIPELN n (0 without it)
static int read_pipe_opts(const strtab *lines) {
    for (int i = 0; i < lines->n; i++) {
        const char *p = lines->s[i];
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (strncmp(p, "#PIPELN", 7) == 0 && (p[7] == ' ' || p[7] == '\t')) {
            return atoi(p + 8);
        }
    }
    return 0;
}

// whether the instruction writes the accumulator (isa.tsv's acc column)
static int writes_acc(const char *mn) {
    int i = isa_find(mn);
    return i < 0 || strchr(isa[i].acc, 'w') != NULL;
}

static int in_list(const char *mn, const char *const *l) {
    for (; *l; l++) {
        if (strcmp(mn, *l) == 0) {
            return 1;
        }
    }
    return 0;
}

// at #PIPELN 1 and up, the producers a reader can follow with no slot: a load
// or a compare before a JIZ/JNZ, a load or an add before an LDI/ILI
static int short_test(const char *reader, const char *prev) {
    static const char *const loads[] = {"LOD",     "P_LOD", "LDI",   "ILI", "LOD_V",
                                        "P_LOD_V", "LDI_V", "SET_P", "POP", NULL};
    static const char *const cmps[] = {"LES",   "S_LES",  "GRE",   "S_GRE",  "EQU", "S_EQU",
                                       "F_LES", "SF_LES", "F_GRE", "SF_GRE", NULL};
    static const char *const adds[] = {"ADD", "S_ADD", "ADD_V", "INC", "P_INC", NULL};
    if (in_list(prev, loads)) {
        return 1;
    }
    if (reader[0] == 'J') {
        return in_list(prev, cmps);
    }
    return in_list(prev, adds);
}

static int is_imlt(const char *mn) {
    return strcmp(mn, "MLT") == 0 || strcmp(mn, "S_MLT") == 0 || strcmp(mn, "MLT_V") == 0 ||
           strcmp(mn, "MLH") == 0 || strcmp(mn, "S_MLH") == 0;
}

// the instructions whose ALU operation goes through the normaliser (ula.sv's
// is_norm: ops 3, 5, 7, 25, 26, 47, 48): with #PIPELN option 4 their result comes a
// cycle late. F_ROT is not one (its result skips the normaliser, #159)
static const char *nslot_mn[] = {"F_ADD",  "F_ADD_V", "SF_ADD",  "F_SU1",  "F_SU2", "SF_SU1",
                                 "SF_SU2", "F_MLT",   "F_MLT_V", "SF_MLT", "F_QUO", "I2F",
                                 "I2F_M",  "P_I2F_M", "F_INN",   "PF_INN", NULL};
static int in_nslot(const char *mn) {
    return in_list(mn, nslot_mn);
}

// the instructions after which a slot comes with these options
static int has_slot(const char *mn, int opts) {
    return ((opts & 2) && is_imlt(mn)) || ((opts & 4) && in_nslot(mn));
}

static void operand_of(const char *text, char *op, size_t cap) {
    char mn[32];
    line_mnemonic(text, mn, sizeof mn);
    op[0] = 0;
    const char *p = strstr(text, mn);
    if (!p) {
        return;
    }
    p += strlen(mn);
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    size_t n = 0;
    while (p[n] && !isspace((unsigned char)p[n]) && n + 1 < cap) {
        n++;
    }
    snprintf(op, cap, "%.*s", (int)n, p);
}

static int has_label(const char *text) {
    const char *p = text;
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    return *p == '@';
}

// ---- asm_mltslot: the slot after an MLT (#PIPELN option 2) ----------------------
// (and, with option 4, after an instruction whose result goes through the
// normaliser, #240: nslot_mn). The slot takes the SET, SET_V or PSH right
// before the MLT when it can: they write the ALU output of the cycle before
// their own, and in the MLT's own cycle that is still the acc they read (the
// division's first slot, #113). Not an OUT: it puts out the acc after its own
// cycle, which in the slot is already the product. Not when it stores the
// MLT's own operand, pushes the word an S_MLT pops (or a word under one an
// instruction pushes), follows an INC (the MLT would then be right after the
// INC, #203), or a label sits on either line (a jump would skip or repeat
// it); never after an input (F_INN, PF_INN): in its own cycle the ALU gives
// back its second operand, which for them is the input port, not the acc;
// and never into F_QUO's, whose instruction before it is in the division's
// window. Otherwise a NOP. A JIZ, JNZ, LDI or ILI right after the slot gets a
// NOP too: the product reaches the registered acc a cycle later.
int asm_mltslot(const char *asm_path, const char *pc_path) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, pc = {0};
    read_lines(f, &lines);
    fclose(f);
    int added = 0, filled = 0, mapped = 0;
    int *seq = NULL, *row = NULL;
    char *moved = NULL, *slot = NULL;
    int opts = read_pipe_opts(&lines);
    if ((opts & 6) == 0) {
        goto done;
    }
    if (pc_path && (f = fopen(pc_path, "r"))) {
        read_lines(f, &pc);
        fclose(f);
    }

    // the new order: line indices (-1: a NOP), each with its row of the pc map (-1: none)
    seq = xmalloc((size_t)(2 * lines.n + 4) * sizeof(int));
    row = xmalloc((size_t)(2 * lines.n + 4) * sizeof(int));
    moved = xcalloc((size_t)lines.n + 1, 1);
    slot =
        xcalloc((size_t)(2 * lines.n + 4), 1); // per entry of seq: it is a slot (filled or a NOP)
    int ns = 0, k = 0;
    for (int ln = 0; ln < lines.n; ln++) {
        char mn[32];
        line_mnemonic(lines.s[ln], mn, sizeof mn);
        int ik = mn[0] ? k++ : -1;
        if (moved[ln]) {
            continue;
        }
        if (!mn[0] || !has_slot(mn, opts)) {
            seq[ns] = ln;
            row[ns++] = ik;
            continue;
        }

        int pj = ns - 1; // the instruction before the MLT
        while (pj >= 0 && seq[pj] >= 0) {
            char m2[32];
            line_mnemonic(lines.s[seq[pj]], m2, sizeof m2);
            if (m2[0]) {
                break;
            }
            pj--;
        }
        int pp = pj - 1; // and the one before that
        while (pp >= 0 && seq[pp] >= 0) {
            char m2[32];
            line_mnemonic(lines.s[seq[pp]], m2, sizeof m2);
            if (m2[0]) {
                break;
            }
            pp--;
        }
        int fill = 0;
        // never the slot of the instruction before (a SET moved there would
        // move again and leave that one with no slot)
        if (pj >= 0 && seq[pj] >= 0 && !slot[pj] && !has_label(lines.s[ln]) &&
            !has_label(lines.s[seq[pj]])) {
            char pm[32], po[256], mo[256], qm[32] = "";
            line_mnemonic(lines.s[seq[pj]], pm, sizeof pm);
            operand_of(lines.s[seq[pj]], po, sizeof po);
            operand_of(lines.s[ln], mo, sizeof mo);
            if (pp >= 0 && seq[pp] >= 0) {
                line_mnemonic(lines.s[seq[pp]], qm, sizeof qm);
            }
            // a PSH moved past an instruction that pops or pushes the data
            // stack would change what it pops or the order of the pushes
            int stack =
                strncmp(mn, "S_", 2) == 0 || strncmp(mn, "SF_", 3) == 0 || strncmp(mn, "P", 1) == 0;
            int input = strcmp(mn, "F_INN") == 0 || strcmp(mn, "PF_INN") == 0;
            // F_QUO ends a division: the instruction before it is in the
            // division's window, and moving it past the read would shorten
            // the window (asm_div_slot, #113)
            int quo = strcmp(mn, "F_QUO") == 0;
            int reader = strcmp(pm, "SET") == 0 || strcmp(pm, "SET_V") == 0 ||
                         (strcmp(pm, "PSH") == 0 && !stack);
            fill = reader && !input && !quo && (po[0] == 0 || strcmp(po, mo) != 0) &&
                   strcmp(qm, "INC") != 0 && strcmp(qm, "P_INC") != 0;
        }
        if (fill) {
            int pl = seq[pj], pr = row[pj];
            for (int q = pj; q < ns - 1; q++) {
                seq[q] = seq[q + 1];
                row[q] = row[q + 1];
                slot[q] = slot[q + 1];
            }
            ns--;
            seq[ns] = ln;
            row[ns] = ik;
            slot[ns++] = 0; // the MLT
            seq[ns] = pl;
            row[ns] = pr;
            slot[ns++] = 1; // its slot: the instruction from before it
            filled++;
        } else {
            seq[ns] = ln;
            row[ns] = ik;
            slot[ns++] = 0;
            seq[ns] = -1;
            row[ns] = ik;
            slot[ns++] = 1; // a NOP, on the MLT's source line
            added++;
        }
        int nx = ln + 1; // the lines up to the next instruction
        while (nx < lines.n) {
            char m3[32];
            line_mnemonic(lines.s[nx], m3, sizeof m3);
            if (m3[0]) {
                break;
            }
            seq[ns] = nx;
            row[ns++] = -1;
            moved[nx] = 1;
            nx++;
        }
        if (nx < lines.n) {
            char m4[32];
            line_mnemonic(lines.s[nx], m4, sizeof m4);
            if (reads_fast(m4)) {
                seq[ns] = -1;
                row[ns++] = k;
                added++;
            } // on the reader's source line
        }
    }
    if (added + filled == 0) {
        goto done;
    }

    f = fopen(asm_path, "w");
    if (!f) {
        added = -1;
        goto done;
    }
    for (int i = 0; i < ns; i++) {
        fputs(seq[i] < 0 ? "NOP\n" : lines.s[seq[i]], f);
    }
    fclose(f);
    if (pc.n > 0) {
        f = fopen(pc_path, "w");
        if (!f) {
            added = -1;
            goto done;
        }
        for (int i = 0; i < ns; i++) {
            if (row[i] >= 0 && row[i] < pc.n) {
                fputs(pc.s[row[i]], f);
                if (seq[i] < 0) {
                    mapped++;
                }
            }
        }
        fclose(f);
    } else {
        mapped = added;
    }
    printf(MSG_INFO_PIPELN_SLOTS, filled, added, opts);
done:
    free(seq);
    free(row);
    free(moved);
    free(slot);
    st_free(&lines);
    st_free(&pc);
    return added < 0 ? -1 : mapped;
}

int asm_normnop(const char *asm_path, const char *pc_path) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, pc = {0};
    read_lines(f, &lines);
    fclose(f);
    if (pc_path && (f = fopen(pc_path, "r"))) {
        read_lines(f, &pc);
        fclose(f);
    }
    int opts = read_pipe_opts(&lines);

    // the instruction each line holds (-1: none), and which JIZ/JNZ/LDI/ILI get a NOP before them
    int *ins_of = xmalloc((lines.n + 1) * sizeof(int));
    char (*mn)[32] = xmalloc((lines.n + 1) * sizeof(*mn));
    char *pad = xcalloc(lines.n + 1, 1); // per instruction: a NOP goes before it
    int n = 0, prev = -1, added = 0, mapped = 0;
    for (int ln = 0; ln < lines.n; ln++) {
        line_mnemonic(lines.s[ln], mn[ln], sizeof(mn[ln]));
        ins_of[ln] = mn[ln][0] ? n++ : -1;
        if (ins_of[ln] < 0) {
            continue;
        }
        if (reads_fast(mn[ln]) && prev >= 0 &&
            (asm_is_norm(mn[prev]) ||
             ((opts & 1) && writes_acc(mn[prev]) && !short_test(mn[ln], mn[prev])))) {
            pad[ins_of[ln]] = 1;
            added++;
        }
        prev = ln;
    }
    if (added == 0) {
        goto done;
    }

    f = fopen(asm_path, "w");
    if (!f) {
        added = -1;
        goto done;
    }
    for (int ln = 0; ln < lines.n; ln++) {
        if (ins_of[ln] >= 0 && pad[ins_of[ln]]) {
            fputs("NOP\n", f);
        }
        fputs(lines.s[ln], f);
    }
    fclose(f);

    if (pc.n > 0) // the NOP takes its reader's source line
    {
        f = fopen(pc_path, "w");
        if (!f) {
            added = -1;
            goto done;
        }
        for (int i = 0; i < pc.n; i++) {
            if (pad[i]) {
                fputs(pc.s[i], f);
                mapped++;
            }
            fputs(pc.s[i], f);
        }
        fclose(f);
    } else {
        mapped = added;
    }
    if ((opts & 1) == 0) {
        printf(MSG_INFO_NORM_NOP, added);
    } else {
        printf(MSG_INFO_PIPELN_NOP, added, opts);
    }

done:
    free(pad);
    free(mn);
    free(ins_of);
    st_free(&lines);
    st_free(&pc);
    return added < 0 ? -1 : mapped;
}

// ---- asm_depth: how deep the two stacks get -----------------------------------------
// See asm_share.h. A routine is the code a CAL target reaches until its RETs
// (plus the entry at address 0 and the interrupt point). For each one, once
// the routines it calls are known: the data-stack depth it reaches above its
// entry, its net effect at RET (a callee pops its arguments: negative), and
// how many calls deep it goes.

typedef struct {
    int n;         // instructions
    int *op, *tgt; // row of isa[]; instruction a jump or call goes to (-1: none)
    int *entry;    // instruction -> routine index (-1: not an entry)
    int *state;    // routine: 0 not yet, 1 being walked (a call back to it: recursion), 2 done
    int *net, *maxd, *maxc;
    int itr;         // the #ITRAD instruction (-1: none)
    int itr_held;    // words held right before it on a path that reaches it:
                     // the data stack's, or -1 inside a routine a CAL enters
    const char *why; // why the depths could not be worked out (NULL: they could)
} dp_ctx;

static void dp_walk(dp_ctx *c, int r, int start) {
    if (c->why) {
        return;
    }
    if (c->state[r] == 1) {
        c->why = MSG_WHY_RECURSION;
        return;
    }
    if (c->state[r] == 2) {
        return;
    }
    c->state[r] = 1;

    int n = c->n, unset = INT_MIN;
    int *dep = xmalloc((n + 1) * sizeof(int));
    int *work = xmalloc((n + 1) * sizeof(int)), nw = 0;
    for (int i = 0; i < n; i++) {
        dep[i] = unset;
    }
    int net = unset, maxd = 0, maxc = 0;

#define GO(k, v)                                                                                   \
    do {                                                                                           \
        int k_ = (k), v_ = (v);                                                                    \
        if (k_ < 0 || k_ >= n) {                                                                   \
            c->why = MSG_WHY_OFF_END;                                                              \
            break;                                                                                 \
        }                                                                                          \
        if (dep[k_] == unset) {                                                                    \
            dep[k_] = v_;                                                                          \
            work[nw++] = k_;                                                                       \
        } else if (dep[k_] != v_) {                                                                \
            c->why = MSG_WHY_TWO_DEPTHS;                                                           \
        }                                                                                          \
    } while (0)

    GO(start, 0);
    while (nw > 0 && !c->why) {
        int i = work[--nw], d = dep[i];
        const as_isa *x = &isa[c->op[i]];
        // the program reaches the #ITRAD point on its own: the stacks must be
        // empty there, as the pulse leaves them (#188); the walk that starts
        // at it starts empty
        if (i == c->itr && start != c->itr && c->itr_held == 0) {
            c->itr_held = (r != 0) ? -1 : d;
        }
        if (strcmp(x->stk, "push") == 0) {
            d++;
        } else if (strcmp(x->stk, "pop") == 0) {
            d--;
        }
        if (d > maxd) {
            maxd = d;
        }
        if (strcmp(x->flow, "jmp") == 0) {
            GO(c->tgt[i], d);
        } else if (strcmp(x->flow, "cond") == 0) {
            GO(c->tgt[i], d);
            GO(i + 1, d);
        } else if (strcmp(x->flow, "call") == 0) {
            int q = c->entry[c->tgt[i]];
            dp_walk(c, q, c->tgt[i]);
            if (c->why) {
                break;
            }
            if (d + c->maxd[q] > maxd) {
                maxd = d + c->maxd[q];
            }
            if (1 + c->maxc[q] > maxc) {
                maxc = 1 + c->maxc[q];
            }
            GO(i + 1, d + c->net[q]);
        } else if (strcmp(x->flow, "ret") == 0) {
            if (net == unset) {
                net = d;
            } else if (net != d) {
                c->why = MSG_WHY_TWO_RETS;
            }
        } else {
            GO(i + 1, d);
        }
    }
#undef GO

    c->net[r] = net == unset ? 0 : net;
    c->maxd[r] = maxd;
    c->maxc[r] = maxc;
    c->state[r] = 2;
    free(dep);
    free(work);
}

int asm_depth(const char *asm_path, int *sdepth, int *ddepth, int *itr_held, const char **why_out) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, labels = {0};
    read_lines(f, &lines);
    fclose(f);

    int *lab_at = NULL, lab_cap = 0, n = 0, itr = -1, ret = 0;
    int *op = NULL, *tgl = NULL, tgl_cap = 0, op_cap = 0;
    const char *why = NULL;
    *sdepth = *ddepth = 0;
    if (itr_held) {
        *itr_held = 0;
    }

    for (int ln = 0; ln < lines.n && !why; ln++) // parse: labels, #ITRAD, instructions
    {
        char *text = lines.s[ln];
        int end = (int)strlen(text);
        char *cm = strstr(text, "//");
        if (cm) {
            end = (int)(cm - text);
        }
        split_toks(&g_toks, text, end);
        int *ts = g_toks.ts, *tl = g_toks.tl, nt = g_toks.n;
        char *tok;
        int t = 0;
        for (; t < nt && text[ts[t]] == '@'; t++) {
            tok = tok_of(text + ts[t] + 1, tl[t] - 1);
            int li = lab_add(&labels, &lab_at, &lab_cap, tok); // may move lab_at
            lab_at[li] = n;
        }
        if (t >= nt) {
            continue;
        }
        tok = tok_of(text + ts[t], tl[t]);
        if (tok[0] == '#') {
            if (strcmp(tok, "#ITRAD") == 0) {
                itr = n;
            }
            continue;
        }

        op = grow(op, &op_cap, n, sizeof(int));
        tgl = grow(tgl, &tgl_cap, n, sizeof(int));
        op[n] = isa_find(tok);
        tgl[n] = -1;
        if (op[n] < 0) {
            why = MSG_WHY_UNKNOWN_INS;
            break;
        }
        if (strcmp(isa[op[n]].cls, "code") == 0 && t + 1 < nt) {
            tok = tok_of(text + ts[t + 1], tl[t + 1]);
            tgl[n] = lab_add(&labels, &lab_at, &lab_cap, tok);
        }
        n++;
    }

    dp_ctx c = {0};
    c.n = n;
    c.op = op;
    c.tgt = xmalloc((n + 1) * sizeof(int));
    c.entry = xmalloc((n + 1) * sizeof(int));
    for (int i = 0; i < n && !why; i++) {
        c.tgt[i] = tgl[i] >= 0 ? lab_at[tgl[i]] : -1;
        if (tgl[i] >= 0 && (c.tgt[i] < 0 || c.tgt[i] >= n)) {
            why = MSG_WHY_NO_LABEL;
        }
        c.entry[i] = -1;
    }
    int nr = 0;
    if (!why && n > 0) {
        c.entry[0] = nr++;
        if (itr >= 0 && itr < n && c.entry[itr] < 0) {
            c.entry[itr] = nr++;
        }
        for (int i = 0; i < n; i++) {
            if (strcmp(isa[op[i]].flow, "call") == 0 && c.entry[c.tgt[i]] < 0) {
                c.entry[c.tgt[i]] = nr++;
            }
        }
    }
    c.state = xcalloc(nr + 1, sizeof(int));
    c.net = xcalloc(nr + 1, sizeof(int));
    c.maxd = xcalloc(nr + 1, sizeof(int));
    c.maxc = xcalloc(nr + 1, sizeof(int));
    c.itr = (itr >= 0 && itr < n) ? itr : -1;
    c.why = why;
    if (!c.why && n > 0) {
        dp_walk(&c, 0, 0);
        if (itr >= 0 && itr < n) {
            dp_walk(&c, c.entry[itr], itr);
        }
    }
    why = c.why;

    if (!why && n > 0) {
        int d = c.maxd[0], s = c.maxc[0];
        // the pulse empties both stacks (core.sv, #188): the code after the
        // #ITRAD point starts from nothing, so the deeper of the two paths
        // sizes each stack. Before, the pulse left whatever was held and its
        // peaks were added on top of the program's.
        if (itr >= 0 && itr < n) {
            int q = c.entry[itr];
            if (c.maxd[q] > d) {
                d = c.maxd[q];
            }
            if (c.maxc[q] > s) {
                s = c.maxc[q];
            }
        }
        // the deepest point, a word per word held: the simulation's flag
        // (core.sv, stack) rises on an overflow, a push with DEPTH words held.
        // It used to rise when the stack became full, and every depth was one
        // word more than the program needs (#145). At least 1: a stack exists
        // whether the program uses it or not.
        *ddepth = d < 1 ? 1 : d;
        *sdepth = s < 1 ? 1 : s;
        if (itr_held) {
            *itr_held = c.itr_held;
        }
        ret = 1;
    }
    if (why_out) {
        *why_out = why;
    }

    free(c.tgt);
    free(c.entry);
    free(c.state);
    free(c.net);
    free(c.maxd);
    free(c.maxc);
    free(op);
    free(tgl);
    free(lab_at);
    st_free(&labels);
    st_free(&lines);
    return ret;
}

// ---- asm_divk: a division by a constant, or the product by its reciprocal ----------------
// See asm_share.h.

static int marker_of(const char *text) // 1 #DIVK, 2 #MULK, 3 #ENDK, 0 none
{
    while (*text == ' ' || *text == '\t') {
        text++;
    }
    if (strncmp(text, "#DIVK", 5) == 0) {
        return 1;
    }
    if (strncmp(text, "#MULK", 5) == 0) {
        return 2;
    }
    if (strncmp(text, "#ENDK", 5) == 0) {
        return 3;
    }
    return 0;
}

int asm_divk(const char *asm_path, const char *pc_path) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, pc = {0};
    read_lines(f, &lines);
    fclose(f);

    // where each line sits (0 outside, 1 the division, 2 the product) and
    // whether a float division outside the blocks needs the divider anyway
    char *part = xcalloc(lines.n + 1, 1);
    int blocks = 0, need = 0, in = 0;
    char mn[32];
    for (int ln = 0; ln < lines.n; ln++) {
        int m = marker_of(lines.s[ln]);
        if (m) {
            in = m == 3 ? 0 : m;
            blocks += m == 1;
            part[ln] = 3;
            continue;
        }
        part[ln] = (char)in;
        line_mnemonic(lines.s[ln], mn, sizeof(mn));
        if (in == 0 && (strcmp(mn, "F_DIV") == 0 || strcmp(mn, "SF_DIV") == 0)) {
            need = 1;
        }
    }
    int removed = 0;
    if (blocks == 0) {
        goto done;
    }

    // the part that goes: the product when the divider is there anyway, else
    // the division; its labels (none is expected) move to the next kept line
    char drop = need ? 2 : 1;
    if (pc_path && (f = fopen(pc_path, "r"))) {
        read_lines(f, &pc);
        fclose(f);
    }
    char *keep_pc = xmalloc(pc.n + 1);
    memset(keep_pc, 1, pc.n + 1);
    f = fopen(asm_path, "w");
    if (!f) {
        free(keep_pc);
        removed = -1;
        goto done;
    }
    char *carry = xstrdup(""); // the labels of dropped lines, for the next kept one
    for (int ln = 0, i = 0; ln < lines.n; ln++) {
        const char *text = lines.s[ln];
        if (part[ln] == 3) {
            continue; // a marker
        }
        line_mnemonic(text, mn, sizeof(mn));
        if (part[ln] == drop) {
            for (const char *p = text; *p;) // keep its labels
            {
                while (*p == ' ' || *p == '\t') {
                    p++;
                }
                if (*p != '@') {
                    break;
                }
                const char *q = p;
                while (*q && *q != ' ' && *q != '\t' && *q != '\n' && *q != '\r') {
                    q++;
                }
                char *c = xasprintf("%s%.*s ", carry, (int)(q - p), p);
                free(carry);
                carry = c;
                p = q;
            }
            if (mn[0]) {
                if (i < pc.n) {
                    keep_pc[i] = 0;
                    removed++;
                }
                i++;
            }
            continue;
        }
        if (carry[0] && mn[0]) {
            fputs(carry, f);
            carry[0] = 0;
        }
        fputs(text, f);
        if (mn[0]) {
            i++;
        }
    }
    free(carry);
    fclose(f);

    if (pc.n > 0 && removed > 0) {
        f = fopen(pc_path, "w");
        if (!f) {
            free(keep_pc);
            removed = -1;
            goto done;
        }
        for (int i = 0; i < pc.n; i++) {
            if (keep_pc[i]) {
                fputs(pc.s[i], f);
            }
        }
        fclose(f);
    }
    free(keep_pc);
    printf(need ? MSG_INFO_DIVK_KEPT : MSG_INFO_DIVK_RECIPROCAL, blocks);

done:
    free(part);
    st_free(&lines);
    st_free(&pc);
    return removed;
}

// ---- asm_unread: a variable written and never read is not in the program ----------
// See asm_share.h.

int asm_unread(const char *asm_path, const char *pc_path, void (*gone)(const char *name),
               int (*keep)(const char *name)) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, names = {0}, pc = {0};
    read_lines(f, &lines);
    fclose(f);

    int *set_of =
        xmalloc((lines.n + 1) * sizeof(int)); // per line: name its SET / SET_P writes (-1: none)
    int *ins_of = xmalloc((lines.n + 1) * sizeof(int)); // per line: its instruction (-1: none)
    int *mn_at = xmalloc((lines.n + 1) * sizeof(int));  // per line: where its mnemonic starts
    char *is_set = xcalloc(lines.n + 1, 1);             // per line: 1 SET, 2 SET_P
    char *rd = NULL, *wr = NULL, *out = NULL;
    int rcap = 0, wcap = 0, n = 0, ok = 1, removed = 0, vars = 0;

    for (int ln = 0; ln < lines.n && ok; ln++) {
        char *text = lines.s[ln];
        int end = (int)strlen(text);
        char *cm = strstr(text, "//");
        if (cm) {
            end = (int)(cm - text);
        }
        set_of[ln] = ins_of[ln] = mn_at[ln] = -1;

        split_toks(&g_toks, text, end);
        int *ts = g_toks.ts, *tl = g_toks.tl, nt = g_toks.n;
        int t = 0;
        char *tok;
        while (t < nt && text[ts[t]] == '@') {
            t++;
        }
        if (t >= nt) {
            continue;
        }

        // a directive: any name it holds counts as read (#array*, #SHARE, ...)
        if (text[ts[t]] == '#') {
            for (int k = t + 1; k < nt; k++) {
                tok = tok_of(text + ts[k], tl[k]);
                if (is_literal(tok)) {
                    continue;
                }
                int ni = st_add(&names, tok);
                if (ni >= rcap) {
                    int o = rcap;
                    rd = grow(rd, &rcap, ni, 1);
                    memset(rd + o, 0, rcap - o);
                }
                if (ni >= wcap) {
                    int o = wcap;
                    wr = grow(wr, &wcap, ni, 1);
                    memset(wr + o, 0, wcap - o);
                }
                rd[ni] = 1;
            }
            continue;
        }

        tok = tok_of(text + ts[t], tl[t]);
        int op = isa_find(tok);
        if (op < 0) {
            ok = 0;
            break;
        } // not ours to guess
        ins_of[ln] = n++;
        mn_at[ln] = ts[t];

        const char *cls = isa[op].cls;
        if ((strcmp(cls, "data") == 0 || strcmp(cls, "offset") == 0 || strcmp(cls, "lea") == 0) &&
            t + 1 < nt) {
            tok = tok_of(text + ts[t + 1], tl[t + 1]);
            if (is_literal(tok)) {
                continue;
            }
            int ni = st_add(&names, tok);
            if (ni >= rcap) {
                int o = rcap;
                rd = grow(rd, &rcap, ni, 1);
                memset(rd + o, 0, rcap - o);
            }
            if (ni >= wcap) {
                int o = wcap;
                wr = grow(wr, &wcap, ni, 1);
                memset(wr + o, 0, wcap - o);
            }
            // a SET or SET_P writes the word; anything else reads it, or
            // touches it through an address (an array), which keeps it
            if (strcmp(cls, "data") == 0 && strcmp(isa[op].opnd, "w") == 0) {
                wr[ni] = 1;
                set_of[ln] = ni;
                is_set[ln] = strcmp(isa[op].mn, "SET") == 0 ? 1 : 2;
            } else {
                rd[ni] = 1;
            }
        }
    }
    if (!ok || names.n == 0) {
        goto done;
    }
    if (keep) {
        for (int i = 0; i < names.n; i++) {
            if (keep(names.s[i])) {
                rd[i] = 1; // #WAVE
            }
        }
    }

    // the names that go: written, never read. The two halves of a comp, x and
    // x_i, go together or not at all (asmcomp joins them into comp_x)
    out = xcalloc(names.n + 1, 1);
    for (int i = 0; i < names.n; i++) {
        out[i] = wr[i] && !rd[i];
    }
    for (int i = 0; i < names.n; i++) {
        char *half = xasprintf("%s_i", names.s[i]);
        int j = st_find(&names, half);
        free(half);
        if (j >= 0 && out[i] != out[j]) {
            out[i] = out[j] = 2; // 2: one half is read
        }
    }
    for (int i = 0; i < names.n; i++) {
        if (out[i] == 2) {
            out[i] = 0;
        }
    }
    int drop = 0;
    for (int ln = 0; ln < lines.n; ln++) {
        if (set_of[ln] >= 0 && out[set_of[ln]]) {
            drop++;
        }
    }
    if (drop == 0) {
        goto done;
    }

    // a SET that goes takes its labels to the next instruction: there must be one
    {
        int carry = 0;
        for (int ln = 0; ln < lines.n; ln++) {
            if (ins_of[ln] < 0) {
                continue;
            }
            int lab = memchr(lines.s[ln], '@', mn_at[ln]) != NULL;
            if (is_set[ln] == 1 && out[set_of[ln]]) {
                carry |= lab;
            } else {
                carry = 0;
            }
        }
        if (carry) {
            goto done;
        }
    }

    if (pc_path) {
        FILE *fp = fopen(pc_path, "r");
        if (fp) {
            read_lines(fp, &pc);
            fclose(fp);
        }
    }

    // rewrite: a SET leaves (its labels go on the next instruction), a SET_P
    // becomes the POP it also is
    f = fopen(asm_path, "w");
    if (!f) {
        removed = -1;
        goto done;
    }
    char *dead = xcalloc(n + 1, 1);
    char *lab = xstrdup(""); // the labels of dropped lines, for the next instruction
    for (int ln = 0; ln < lines.n; ln++) {
        char *text = lines.s[ln];
        if (set_of[ln] >= 0 && out[set_of[ln]]) {
            if (is_set[ln] == 1) {
                if (memchr(text, '@', mn_at[ln])) {
                    char *l = xasprintf("%s%.*s", lab, mn_at[ln], text);
                    free(lab);
                    lab = l;
                }
                dead[ins_of[ln]] = 1;
                continue;
            }
            fprintf(f, "%s%.*sPOP\n", lab, mn_at[ln], text); // SET_P
            lab[0] = 0;
            continue;
        }
        if (ins_of[ln] >= 0 && lab[0]) {
            fputs(lab, f);
            lab[0] = 0;
        }
        fputs(text, f);
    }
    free(lab);
    fclose(f);

    if (pc.n > 0) {
        f = fopen(pc_path, "w");
        if (f) {
            for (int i = 0; i < pc.n; i++) {
                if (i < n && dead[i]) {
                    removed++;
                } else {
                    fputs(pc.s[i], f);
                }
            }
            fclose(f);
        }
    }
    free(dead);

    for (int i = 0; i < names.n; i++) {
        if (!out[i]) {
            continue;
        }
        size_t k = strlen(names.s[i]);
        if (k > 2 &&
            strcmp(names.s[i] + k - 2, "_i") == 0) // the imaginary half of a comp that goes
        {
            char *base = xasprintf("%.*s", (int)(k - 2), names.s[i]);
            int j = st_find(&names, base);
            free(base);
            if (j >= 0 && out[j]) {
                continue;
            }
        }
        vars++;
        if (gone) {
            gone(names.s[i]);
        }
    }
    printf(MSG_INFO_UNREAD_VARS, vars, drop);

done:
    free(set_of);
    free(ins_of);
    free(mn_at);
    free(is_set);
    free(rd);
    free(wr);
    free(out);
    st_free(&lines);
    st_free(&names);
    st_free(&pc);
    return removed;
}

// ---- asm_callarg: no argument for a function that never reads it ------------
// See asm_share.h.

// the word that reads a divider's result (QUO, REM, F_QUO)
static int div_read(const char *mn) {
    return strcmp(mn, "QUO") == 0 || strcmp(mn, "REM") == 0 || strcmp(mn, "F_QUO") == 0;
}

// an instruction that changes nothing but the acc: no stack, flow, I/O, link,
// divider, and no data word written
static int acc_only(int op) {
    const as_isa *d = &isa[op];
    return (strcmp(d->acc, "w") == 0 || strcmp(d->acc, "rw") == 0) && strcmp(d->stk, "-") == 0 &&
           strcmp(d->flow, "-") == 0 && strcmp(d->io, "-") == 0 && strcmp(d->cls, "link") != 0 &&
           strcmp(d->opnd, "w") != 0 && strcmp(d->opnd, "rw") != 0 &&
           strcmp(d->opnd, "base_w") != 0 && !asm_div_words(d->mn) && !div_read(d->mn);
}

// an instruction that writes the acc without reading it: what the acc held
// before it is lost (a divider's read is left alone: it ends a sequence)
static int acc_kills(int op) {
    return strcmp(isa[op].acc, "w") == 0 && strcmp(isa[op].cls, "link") != 0 &&
           !div_read(isa[op].mn);
}

// a push of the acc that changes nothing else (PSH, or a load that pushes:
// P_LOD, P_F2I_M, ...): followed by a POP, the two leave everything as it was
static int push_load(int op) {
    const as_isa *d = &isa[op];
    return strcmp(d->stk, "push") == 0 && (strcmp(d->acc, "rw") == 0 || strcmp(d->acc, "r") == 0) &&
           strcmp(d->flow, "-") == 0 && strcmp(d->io, "-") == 0 && strcmp(d->cls, "link") != 0 &&
           strcmp(d->opnd, "w") != 0 && strcmp(d->opnd, "rw") != 0 &&
           strcmp(d->opnd, "base_w") != 0 && !asm_div_words(d->mn) && !div_read(d->mn);
}

int asm_callarg(const char *asm_path, const char *pc_path) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, labels = {0}, pc = {0};
    read_lines(f, &lines);
    fclose(f);

    int *op_of =
        xmalloc((lines.n + 1) * sizeof(int)); // per line: its instruction's isa row (-1: none)
    int *mn_at = xmalloc((lines.n + 1) * sizeof(int)); // per line: where its mnemonic starts
    int *tgt_of =
        xmalloc((lines.n + 1) * sizeof(int)); // per line: label a jump or call names (-1: none)
    int *ins_of =
        xmalloc((lines.n + 1) * sizeof(int)); // per line: its instruction index (-1: none)
    char *dead = xcalloc(lines.n + 1, 1);     // per line: 1 if it leaves
    char *jumped = NULL;                      // per label: 1 if a JMP / JIZ / JNZ names it
    int *at = NULL;                           // per label: the line it marks (-1: none)
    int acap = 0, jcap = 0, n = 0, ok = 1, removed = 0, drop = 0;

    for (int ln = 0; ln < lines.n && ok; ln++) {
        char *text = lines.s[ln];
        int end = (int)strlen(text);
        char *cm = strstr(text, "//");
        if (cm) {
            end = (int)(cm - text);
        }
        op_of[ln] = mn_at[ln] = tgt_of[ln] = ins_of[ln] = -1;

        split_toks(&g_toks, text, end);
        int *ts = g_toks.ts, *tl = g_toks.tl, nt = g_toks.n;
        if (nt == 0) {
            continue;
        }
        int t = 0;
        char *tok;
        for (; t < nt && text[ts[t]] == '@'; t++) {
            tok = tok_of(text + ts[t] + 1, tl[t] - 1);
            int li = lab_add(&labels, &at, &acap, tok);
            at[li] = ln;
        }
        if (t >= nt) {
            ok = 0;
            break;
        } // a label alone on its line: not ours to guess
        if (text[ts[t]] == '#') {
            if (strncmp(text + ts[t], "#ITRAD", 6) == 0) {
                ok = 0; // a restart point: leave the file alone
            }
            continue;
        }

        tok = tok_of(text + ts[t], tl[t]);
        int op = isa_find(tok);
        if (op < 0) {
            ok = 0;
            break;
        }
        op_of[ln] = op;
        mn_at[ln] = ts[t];
        ins_of[ln] = n++;
        if (strcmp(isa[op].cls, "code") == 0 && t + 1 < nt) {
            tok = tok_of(text + ts[t + 1], tl[t + 1]);
            int li = lab_add(&labels, &at, &acap, tok);
            tgt_of[ln] = li;
            if (strcmp(isa[op].flow, "call") != 0) {
                if (li >= jcap) {
                    int o = jcap;
                    jumped = grow(jumped, &jcap, li, 1);
                    memset(jumped + o, 0, jcap - o);
                }
                jumped[li] = 1;
            }
        }
    }
    if (!ok) {
        goto done;
    }

    // a call to a function whose first instruction writes the acc without
    // reading it, reached only by calls: the instructions before the CAL that
    // change only the acc compute an argument nobody reads
    for (int ln = 0; ln < lines.n; ln++) {
        if (op_of[ln] < 0 || strcmp(isa[op_of[ln]].flow, "call") != 0 || tgt_of[ln] < 0) {
            continue;
        }
        int li = tgt_of[ln];
        if (li >= acap || at[li] < 0) {
            continue; // not a label of this file
        }
        if (li < jcap && jumped[li]) {
            continue;
        }
        int entry = at[li];
        if (op_of[entry] < 0 || !acc_kills(op_of[entry])) {
            continue;
        }
        int prev = entry - 1; // nothing may run into the function
        while (prev >= 0 && op_of[prev] < 0) {
            prev--;
        }
        if (prev >= 0 && strcmp(isa[op_of[prev]].flow, "jmp") != 0 &&
            strcmp(isa[op_of[prev]].flow, "ret") != 0) {
            continue;
        }

        for (int k = ln - 1; k >= 0 && op_of[k] >= 0 && !dead[k] && acc_only(op_of[k]); k--) {
            dead[k] = 1;
            drop++;
        }
    }

    // a value nobody reads: the instructions that change only the acc, right
    // before one that writes the acc without reading it (LOD 1000.0 whose SET
    // asm_unread took out, then LOD 3). The value can only flow to that next
    // instruction, so a label on it changes nothing. And a load that pushes,
    // right before a POP no jump lands on, changes nothing at all (P_LOD x_i;
    // POP: the imaginary half of a comp whose real half is kept). Each removal
    // can expose another, so the two rules run until neither finds one
    int nouse = 0;
    for (int more = 1; more;) {
        more = 0;
        for (int ln = 0; ln < lines.n; ln++) {
            if (op_of[ln] < 0 || dead[ln]) {
                continue;
            }
            int k = ln - 1;
            while (k >= 0 && dead[k]) {
                k--;
            }
            if (strcmp(isa[op_of[ln]].mn, "POP") == 0 && !memchr(lines.s[ln], '@', mn_at[ln]) &&
                k >= 0 && op_of[k] >= 0 && push_load(op_of[k])) {
                dead[k] = dead[ln] = 1;
                nouse += 2;
                more = 1;
            } else if (acc_kills(op_of[ln])) {
                while (k >= 0 && op_of[k] >= 0 && acc_only(op_of[k])) {
                    dead[k] = 1;
                    nouse++;
                    more = 1;
                    do {
                        k--;
                    } while (k >= 0 && dead[k]);
                }
            }
        }
    }
    if (drop + nouse == 0) {
        goto done;
    }

    if (pc_path) {
        FILE *fp = fopen(pc_path, "r");
        if (fp) {
            read_lines(fp, &pc);
            fclose(fp);
        }
    }

    // rewrite: a line that leaves takes its labels to the next instruction
    f = fopen(asm_path, "w");
    if (!f) {
        removed = -1;
        goto done;
    }
    char *gone = xcalloc(n + 1, 1);
    char *lab = xstrdup(""); // the labels of dropped lines, for the next instruction
    for (int ln = 0; ln < lines.n; ln++) {
        char *text = lines.s[ln];
        if (dead[ln]) {
            if (memchr(text, '@', mn_at[ln])) {
                char *l = xasprintf("%s%.*s", lab, mn_at[ln], text);
                free(lab);
                lab = l;
            }
            gone[ins_of[ln]] = 1;
            continue;
        }
        if (op_of[ln] >= 0 && lab[0]) {
            fputs(lab, f);
            lab[0] = 0;
        }
        fputs(text, f);
    }
    free(lab);
    fclose(f);

    if (pc.n > 0) {
        f = fopen(pc_path, "w");
        if (f) {
            for (int i = 0; i < pc.n; i++) {
                if (i < n && gone[i]) {
                    removed++;
                } else {
                    fputs(pc.s[i], f);
                }
            }
            fclose(f);
        }
    }
    free(gone);
    if (drop) {
        printf(MSG_INFO_UNREAD_ARG, drop);
    }
    if (nouse) {
        printf(MSG_INFO_UNREAD_VALUE, nouse);
    }

done:
    free(op_of);
    free(mn_at);
    free(tgt_of);
    free(ins_of);
    free(dead);
    free(jumped);
    free(at);
    st_free(&lines);
    st_free(&labels);
    st_free(&pc);
    return removed;
}

// ---- asm_fuse: one word where the code wrote two (#38) ------------------------
// See asm_share.h.

// the memory form of a commutative stack operation: P_LOD x; S_ADD is ADD x
static const char *fuse_mem(const char *mn) {
    static const char *const pair[][2] = {
        {"S_ADD", "ADD"}, {"S_MLT", "MLT"}, {"S_AND", "AND"},    {"S_ORR", "ORR"},
        {"S_XOR", "XOR"}, {"S_MLH", "MLH"}, {"SF_ADD", "F_ADD"}, {"SF_MLT", "F_MLT"},
    };
    for (size_t k = 0; k < sizeof pair / sizeof pair[0]; k++) {
        if (strcmp(mn, pair[k][0]) == 0) {
            return pair[k][1];
        }
    }
    return NULL;
}

int asm_fuse(const char *asm_path, const char *pc_path) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, labels = {0}, pc = {0};
    read_lines(f, &lines);
    fclose(f);

    int *mn_at = xmalloc((lines.n + 1) *
                         sizeof(int)); // per line: where its mnemonic starts (-1: no instruction)
    int *mn_len = xmalloc((lines.n + 1) * sizeof(int));
    int *ar_at =
        xmalloc((lines.n + 1) * sizeof(int)); // per line: where its operand starts (-1: none)
    int *ar_len = xmalloc((lines.n + 1) * sizeof(int));
    int *ins_of =
        xmalloc((lines.n + 1) * sizeof(int)); // per line: its instruction index (-1: none)
    char *dead = xcalloc(lines.n + 1, 1);     // per line: 1 if it leaves
    char **mn_new =
        xcalloc(lines.n + 1, sizeof(char *)); // per line: its new mnemonic (NULL: as it is)
    char **ar_new =
        xcalloc(lines.n + 1, sizeof(char *)); // per line: its new operand (NULL: as it is)
    int *at = NULL;                           // per label: the line it marks (-1: none)
    int acap = 0, n = 0, ok = 1, removed = 0, fused = 0;

    for (int ln = 0; ln < lines.n && ok; ln++) {
        char *text = lines.s[ln];
        int end = (int)strlen(text);
        char *cm = strstr(text, "//");
        if (cm) {
            end = (int)(cm - text);
        }
        mn_at[ln] = ar_at[ln] = ins_of[ln] = -1;

        split_toks(&g_toks, text, end);
        int *ts = g_toks.ts, *tl = g_toks.tl, nt = g_toks.n;
        if (nt == 0) {
            continue;
        }
        int t = 0;
        for (; t < nt && text[ts[t]] == '@'; t++) {
            int li = lab_add(&labels, &at, &acap, tok_of(text + ts[t] + 1, tl[t] - 1));
            at[li] = ln;
        }
        if (t >= nt) {
            ok = 0;
            break;
        } // a label alone on its line: not ours to guess
        if (text[ts[t]] == '#') {
            continue;
        }
        if (isa_find(tok_of(text + ts[t], tl[t])) < 0) {
            ok = 0;
            break;
        }
        mn_at[ln] = ts[t];
        mn_len[ln] = tl[t];
        ins_of[ln] = n++;
        if (t + 1 < nt) {
            ar_at[ln] = ts[t + 1];
            ar_len[ln] = tl[t + 1];
        }
    }
    if (!ok) {
        goto done;
    }

// the mnemonic and the operand of a line, as strings (the blocks are the caller's)
#define MN(ln) xasprintf("%.*s", mn_len[ln], lines.s[ln] + mn_at[ln])
#define AR(ln)                                                                                     \
    xasprintf("%.*s", ar_at[ln] < 0 ? 0 : ar_len[ln], ar_at[ln] < 0 ? "" : lines.s[ln] + ar_at[ln])

    // a load that pushes, then a commutative stack operation on the next line
    // (no label lands on it, no directive between): the pushed value op the
    // loaded one is the acc's value op the memory word, one instruction. And
    // PSH; LOD x is P_LOD x
    for (int ln = 0; ln + 1 < lines.n; ln++) {
        int nx = ln + 1;
        if (mn_at[ln] < 0 || mn_at[nx] < 0 || dead[ln] || dead[nx] ||
            memchr(lines.s[nx], '@', mn_at[nx])) {
            continue;
        }
        char *a = MN(ln), *b = MN(nx);
        const char *m = fuse_mem(b);
        if (strcmp(a, "P_LOD") == 0 && m && ar_at[ln] >= 0 && ar_at[nx] < 0) {
            mn_new[ln] = xstrdup(m);
            dead[nx] = 1;
            fused++;
        } else if (strcmp(a, "PSH") == 0 && ar_at[ln] < 0 && strcmp(b, "LOD") == 0 &&
                   ar_at[nx] >= 0) {
            // the PSH line keeps its labels and takes the LOD's operand
            mn_new[ln] = xstrdup("P_LOD");
            ar_new[ln] = AR(nx);
            dead[nx] = 1;
            fused++;
        }
        free(a);
        free(b);
    }

#undef MN
#undef AR
    if (fused == 0) {
        goto done;
    }

    if (pc_path) {
        FILE *fp = fopen(pc_path, "r");
        if (fp) {
            read_lines(fp, &pc);
            fclose(fp);
        }
    }

    // rewrite: a fused line takes its new mnemonic and operand, the line it
    // absorbed leaves (it has no label: checked above)
    f = fopen(asm_path, "w");
    if (!f) {
        removed = -1;
        goto done;
    }
    char *gone = xcalloc(n + 1, 1);
    for (int ln = 0; ln < lines.n; ln++) {
        char *text = lines.s[ln];
        if (dead[ln]) {
            gone[ins_of[ln]] = 1;
            continue;
        }
        if (!mn_new[ln] && !ar_new[ln]) {
            fputs(text, f);
            continue;
        }
        int mend = mn_at[ln] + mn_len[ln];
        int aend = ar_at[ln] < 0 ? mend : ar_at[ln] + ar_len[ln];
        fprintf(f, "%.*s%s", mn_at[ln], text, mn_new[ln] ? mn_new[ln] : "");
        if (!mn_new[ln]) {
            fprintf(f, "%.*s", mn_len[ln], text + mn_at[ln]);
        }
        if (ar_new[ln]) {
            fprintf(f, " %s", ar_new[ln]);
        } else if (ar_at[ln] >= 0) {
            fprintf(f, "%.*s", aend - mend, text + mend);
        }
        fputs(text + aend, f);
    }
    fclose(f);

    if (pc.n > 0) {
        f = fopen(pc_path, "w");
        if (f) {
            for (int i = 0; i < pc.n; i++) {
                if (i < n && gone[i]) {
                    removed++;
                } else {
                    fputs(pc.s[i], f);
                }
            }
            fclose(f);
        }
    }
    free(gone);
    if (fused) {
        printf(MSG_INFO_FUSED, fused);
    }

done:
    for (int ln = 0; ln < lines.n; ln++) {
        free(mn_new[ln]);
        free(ar_new[ln]);
    }
    free(mn_new);
    free(ar_new);
    free(mn_at);
    free(mn_len);
    free(ar_at);
    free(ar_len);
    free(ins_of);
    free(dead);
    free(at);
    st_free(&lines);
    st_free(&labels);
    st_free(&pc);
    return removed;
}

// ---- asm_tail: a call that ends a function is a jump (#38) ----------------------
// See asm_share.h.

int asm_tail(const char *asm_path, const char *pc_path) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, pc = {0};
    read_lines(f, &lines);
    fclose(f);

    int *mn_at = xmalloc((lines.n + 1) *
                         sizeof(int)); // per line: where its mnemonic starts (-1: no instruction)
    int *mn_len = xmalloc((lines.n + 1) * sizeof(int));
    int *ins_of =
        xmalloc((lines.n + 1) * sizeof(int)); // per line: its instruction index (-1: none)
    char *dead = xcalloc(lines.n + 1, 1);     // per line: 1 if it leaves
    char *jump = xcalloc(lines.n + 1, 1);     // per line: 1 if its CAL becomes a JMP
    int n = 0, ok = 1, removed = 0, tail = 0;

    for (int ln = 0; ln < lines.n && ok; ln++) {
        char *text = lines.s[ln];
        int end = (int)strlen(text);
        char *cm = strstr(text, "//");
        if (cm) {
            end = (int)(cm - text);
        }
        mn_at[ln] = ins_of[ln] = -1;
        int p = 0, t0 = -1, tl = 0;
        for (;;) // skip the labels: the first other token
        {
            while (p < end && isspace((unsigned char)text[p])) {
                p++;
            }
            if (p >= end) {
                break;
            }
            int s = p;
            while (p < end && !isspace((unsigned char)text[p])) {
                p++;
            }
            if (text[s] != '@') {
                t0 = s;
                tl = p - s;
                break;
            }
        }
        if (t0 < 0) {
            if (memchr(text, '@', end)) {
                ok = 0;
            }
            continue;
        } // a label alone: not ours to guess
        if (text[t0] == '#') {
            continue;
        }
        if (isa_find(tok_of(text + t0, tl)) < 0) {
            ok = 0;
            break;
        }
        mn_at[ln] = t0;
        mn_len[ln] = tl;
        ins_of[ln] = n++;
    }
    if (!ok) {
        goto done;
    }

    // CAL f, then RET on the very next line with no label on it: f's own RET
    // returns where this one would, and the acc goes through untouched
    for (int ln = 0; ln + 1 < lines.n; ln++) {
        int nx = ln + 1;
        if (mn_at[ln] < 0 || mn_at[nx] < 0 || memchr(lines.s[nx], '@', mn_at[nx])) {
            continue;
        }
        if (mn_len[ln] == 3 && strncmp(lines.s[ln] + mn_at[ln], "CAL", 3) == 0 && mn_len[nx] == 3 &&
            strncmp(lines.s[nx] + mn_at[nx], "RET", 3) == 0) {
            jump[ln] = 1;
            dead[nx] = 1;
            tail++;
        }
    }
    if (tail == 0) {
        goto done;
    }

    if (pc_path) {
        FILE *fp = fopen(pc_path, "r");
        if (fp) {
            read_lines(fp, &pc);
            fclose(fp);
        }
    }
    f = fopen(asm_path, "w");
    if (!f) {
        removed = -1;
        goto done;
    }
    char *gone = xcalloc(n + 1, 1);
    for (int ln = 0; ln < lines.n; ln++) {
        char *text = lines.s[ln];
        if (dead[ln]) {
            gone[ins_of[ln]] = 1;
            continue;
        }
        if (jump[ln]) {
            fprintf(f, "%.*sJMP%s", mn_at[ln], text, text + mn_at[ln] + 3);
        } else {
            fputs(text, f);
        }
    }
    fclose(f);
    if (pc.n > 0) {
        f = fopen(pc_path, "w");
        if (f) {
            for (int i = 0; i < pc.n; i++) {
                if (i < n && gone[i]) {
                    removed++;
                } else {
                    fputs(pc.s[i], f);
                }
            }
            fclose(f);
        }
    }
    free(gone);
    printf(MSG_INFO_TAIL_CALLS, tail);

done:
    free(mn_at);
    free(mn_len);
    free(ins_of);
    free(dead);
    free(jump);
    st_free(&lines);
    st_free(&pc);
    return removed;
}

// ---- asm_jnz: JIZ x; JMP y; @x is JNZ y (#78) -----------------------------------
// See asm_share.h.

// a line's operand (the one token after its mnemonic, before any comment):
// 1 and the token in out, 0 if there is none or anything else follows it
static int line_operand(const char *text, int mn_at, int mn_len, char *out, size_t cap) {
    int end = (int)strlen(text);
    const char *cm = strstr(text, "//");
    if (cm) {
        end = (int)(cm - text);
    }
    int p = mn_at + mn_len;
    while (p < end && isspace((unsigned char)text[p])) {
        p++;
    }
    int s = p;
    while (p < end && !isspace((unsigned char)text[p])) {
        p++;
    }
    if (p == s || (size_t)(p - s) >= cap) {
        return 0;
    }
    memcpy(out, text + s, (size_t)(p - s));
    out[p - s] = 0;
    while (p < end && isspace((unsigned char)text[p])) {
        p++;
    }
    return p == end;
}

// 1 if @name is among the labels in front of a line's mnemonic
static int line_has_label(const char *text, int mn_at, const char *name) {
    size_t nl = strlen(name);
    for (int p = 0; p < mn_at;) {
        while (p < mn_at && isspace((unsigned char)text[p])) {
            p++;
        }
        int s = p;
        while (p < mn_at && !isspace((unsigned char)text[p])) {
            p++;
        }
        if (p > s && text[s] == '@' && (size_t)(p - s - 1) == nl &&
            strncmp(text + s + 1, name, nl) == 0) {
            return 1;
        }
    }
    return 0;
}

int asm_jnz(const char *asm_path, const char *pc_path) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, pc = {0};
    read_lines(f, &lines);
    fclose(f);

    int *mn_at = xmalloc((lines.n + 1) *
                         sizeof(int)); // per line: where its mnemonic starts (-1: no instruction)
    int *mn_len = xmalloc((lines.n + 1) * sizeof(int));
    int *ins_of =
        xmalloc((lines.n + 1) * sizeof(int)); // per line: its instruction index (-1: none)
    char *dead = xcalloc(lines.n + 1, 1);     // per line: 1 if it leaves (the JMP)
    char *jnz = xcalloc(lines.n + 1, 1);      // per line: 1 if its JIZ becomes a JNZ
    char (*to)[256] =
        xcalloc(lines.n + 1, sizeof(*to)); // per JNZ line: where it goes (the JMP's operand)
    int n = 0, ok = 1, removed = 0, made = 0;

    for (int ln = 0; ln < lines.n && ok; ln++) {
        char *text = lines.s[ln];
        int end = (int)strlen(text);
        char *cm = strstr(text, "//");
        if (cm) {
            end = (int)(cm - text);
        }
        mn_at[ln] = ins_of[ln] = -1;
        int p = 0, t0 = -1, tl = 0;
        for (;;) // skip the labels: the first other token
        {
            while (p < end && isspace((unsigned char)text[p])) {
                p++;
            }
            if (p >= end) {
                break;
            }
            int s = p;
            while (p < end && !isspace((unsigned char)text[p])) {
                p++;
            }
            if (text[s] != '@') {
                t0 = s;
                tl = p - s;
                break;
            }
        }
        if (t0 < 0) {
            continue; // blank, or a label alone: never one of the three lines
        }
        if (text[t0] == '#') {
            continue; // a directive (#ITRAD, #TOAQUI...): the same
        }
        if (isa_find(tok_of(text + t0, tl)) < 0) {
            ok = 0;
            break;
        }
        mn_at[ln] = t0;
        mn_len[ln] = tl;
        ins_of[ln] = n++;
    }
    if (!ok) {
        goto done;
    }

// JIZ x, then a JMP y on the very next line with no label on it, then the
// line @x: when the acc is zero both go to x, otherwise to y, which is
// what JNZ y does with x falling through. The three lines in a row also
// keep out a JMP that #ITRAD or #TOAQUI marks (the mark is a line of its own).
#define IS(ln, m) (mn_at[ln] >= 0 && mn_len[ln] == 3 && strncmp(lines.s[ln] + mn_at[ln], m, 3) == 0)
    for (int ln = 0; ln + 2 < lines.n; ln++) {
        int j = ln + 1, x = ln + 2;
        char lab[256];
        if (!IS(ln, "JIZ") || !IS(j, "JMP") || mn_at[x] < 0) {
            continue;
        }
        if (memchr(lines.s[j], '@', (size_t)mn_at[j])) {
            continue; // something jumps to the JMP itself
        }
        if (!line_operand(lines.s[ln], mn_at[ln], 3, lab, sizeof(lab))) {
            continue;
        }
        if (!line_operand(lines.s[j], mn_at[j], 3, to[ln], sizeof(to[ln]))) {
            continue;
        }
        if (!line_has_label(lines.s[x], mn_at[x], lab)) {
            continue;
        }
        jnz[ln] = 1;
        dead[j] = 1;
        made++;
        ln = j; // the JMP is gone: not a JIZ's partner again
    }
#undef IS
    if (made == 0) {
        goto done;
    }

    if (pc_path) {
        FILE *fp = fopen(pc_path, "r");
        if (fp) {
            read_lines(fp, &pc);
            fclose(fp);
        }
    }
    f = fopen(asm_path, "w");
    if (!f) {
        removed = -1;
        goto done;
    }
    char *gone = xcalloc(n + 1, 1);
    for (int ln = 0; ln < lines.n; ln++) {
        char *text = lines.s[ln];
        if (dead[ln]) {
            gone[ins_of[ln]] = 1;
            continue;
        }
        if (!jnz[ln]) {
            fputs(text, f);
            continue;
        }
        const char *cm = strstr(text, "//"); // the JIZ's labels and comment stay
        fprintf(f, "%.*sJNZ %s", mn_at[ln], text, to[ln]);
        if (cm) {
            fprintf(f, " %s", cm);
        } else {
            fputc('\n', f);
        }
    }
    fclose(f);
    if (pc.n > 0) // the JNZ keeps the JIZ's source line
    {
        f = fopen(pc_path, "w");
        if (f) {
            for (int i = 0; i < pc.n; i++) {
                if (i < n && gone[i]) {
                    removed++;
                } else {
                    fputs(pc.s[i], f);
                }
            }
            fclose(f);
        }
    }
    free(gone);
    printf(MSG_INFO_JNZ, made);

done:
    free(mn_at);
    free(mn_len);
    free(ins_of);
    free(dead);
    free(jnz);
    free(to);
    st_free(&lines);
    st_free(&pc);
    return removed;
}

// ---- asm_inc: LOD k; ADD 1; SET k is INC k (#203) ------------------------------
// See asm_share.h.

int asm_inc(const char *asm_path, const char *pc_path) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, pc = {0};
    read_lines(f, &lines);
    fclose(f);

    int *mn_at = xmalloc((lines.n + 1) *
                         sizeof(int)); // per line: where its mnemonic starts (-1: no instruction)
    int *mn_len = xmalloc((lines.n + 1) * sizeof(int));
    int *ins_of =
        xmalloc((lines.n + 1) * sizeof(int));          // per line: its instruction index (-1: none)
    int *op_of = xmalloc((lines.n + 1) * sizeof(int)); // per line: its isa index
    char *dead = xcalloc(lines.n + 1, 1);              // per line: 1 if it leaves
    char *inc = xcalloc(lines.n + 1, 1); // per line: 1 its LOD becomes INC, 2 its P_LOD P_INC
    char *after =
        xcalloc(lines.n + 1, 1); // per line: 1 if it runs right after an INC, so no INC itself
    char (*var)[256] = xcalloc(lines.n + 1, sizeof(*var)); // per INC line: k
    int n = 0, ok = 1, removed = 0, made = 0;

    for (int ln = 0; ln < lines.n && ok; ln++) {
        char *text = lines.s[ln];
        int end = (int)strlen(text);
        char *cm = strstr(text, "//");
        if (cm) {
            end = (int)(cm - text);
        }
        mn_at[ln] = ins_of[ln] = op_of[ln] = -1;
        int p = 0, t0 = -1, tl = 0;
        for (;;) // skip the labels: the first other token
        {
            while (p < end && isspace((unsigned char)text[p])) {
                p++;
            }
            if (p >= end) {
                break;
            }
            int s0 = p;
            while (p < end && !isspace((unsigned char)text[p])) {
                p++;
            }
            if (text[s0] != '@') {
                t0 = s0;
                tl = p - s0;
                break;
            }
        }
        if (t0 < 0 || text[t0] == '#') {
            continue; // blank, a label alone, a directive
        }
        int op = isa_find(tok_of(text + t0, tl));
        if (op < 0) {
            ok = 0;
            break;
        }
        mn_at[ln] = t0;
        mn_len[ln] = tl;
        ins_of[ln] = n++;
        op_of[ln] = op;
    }
    if (!ok) {
        goto done;
    }

#define IS(ln, m) (op_of[ln] >= 0 && strcmp(isa[op_of[ln]].mn, m) == 0)
#define LABELED(ln) (memchr(lines.s[ln], '@', (size_t)mn_at[ln]) != NULL)
#define OPND(ln, o) line_operand(lines.s[ln], mn_at[ln], mn_len[ln], o, sizeof(o))
    for (int ln = 0; ln + 2 < lines.n; ln++) {
        int a = ln + 1, w = ln + 2;
        char k[256], one[256], k2[256];
        int pl = IS(ln, "P_LOD");
        if (!pl && !IS(ln, "LOD")) {
            continue;
        }
        if (after[ln]) {
            continue; // an INC would write right after one
        }
        if (!IS(a, "ADD") || !IS(w, "SET")) {
            continue;
        }
        if (LABELED(a) || LABELED(w)) {
            continue; // a jump enters in the middle
        }
        if (!OPND(ln, k) || !OPND(a, one) || !OPND(w, k2)) {
            continue;
        }
        if (is_literal(k) || strcmp(one, "1") != 0 || strcmp(k, k2) != 0) {
            continue;
        }

        // the instruction right after the SET is the first to run after the
        // INC: it must not write a data word nor name k (core.sv, g_inc_wr), and
        // it does not become an INC itself. Neither compiler reloads k there
        // (2026-11-12: the only LOD k after an increment in the tests has a
        // label, so a jump also reaches it), so nothing is done to make room.
        int nx = w + 1;
        while (nx < lines.n && mn_at[nx] < 0) {
            nx++;
        }
        if (nx < lines.n) {
            char o[256];
            if ((OPND(nx, o) && strcmp(o, k) == 0) || asm_writes_data(isa[op_of[nx]].mn)) {
                continue;
            }
            after[nx] = 1;
        }
        inc[ln] = pl ? 2 : 1;
        snprintf(var[ln], sizeof(var[ln]), "%s", k);
        dead[a] = dead[w] = 1;
        made++;
        ln = w;
    }
#undef IS
#undef LABELED
#undef OPND
    if (made == 0) {
        goto done;
    }

    if (pc_path) {
        FILE *fp = fopen(pc_path, "r");
        if (fp) {
            read_lines(fp, &pc);
            fclose(fp);
        }
    }
    f = fopen(asm_path, "w");
    if (!f) {
        removed = -1;
        goto done;
    }
    char *gone = xcalloc(n + 1, 1);
    for (int ln = 0; ln < lines.n; ln++) {
        char *text = lines.s[ln];
        if (dead[ln]) {
            gone[ins_of[ln]] = 1;
            continue;
        }
        if (!inc[ln]) {
            fputs(text, f);
            continue;
        }
        const char *cm = strstr(text, "//"); // the labels and the comment stay
        fprintf(f, "%.*s%s %s", mn_at[ln], text, inc[ln] == 2 ? "P_INC" : "INC", var[ln]);
        if (cm) {
            fprintf(f, " %s", cm);
        } else {
            fputc('\n', f);
        }
    }
    fclose(f);
    if (pc.n > 0) // the INC keeps the LOD's source line
    {
        f = fopen(pc_path, "w");
        if (f) {
            for (int i = 0; i < pc.n; i++) {
                if (i < n && gone[i]) {
                    removed++;
                } else {
                    fputs(pc.s[i], f);
                }
            }
            fclose(f);
        }
    }
    free(gone);
    printf(MSG_INFO_INC, made);

done:
    free(mn_at);
    free(mn_len);
    free(ins_of);
    free(op_of);
    free(dead);
    free(inc);
    free(after);
    free(var);
    st_free(&lines);
    st_free(&pc);
    return removed;
}

// ---- asm_divslot: the SET or PSH before a division fills its first slot (#113) ---
// See asm_share.h.

int asm_divslot(const char *asm_path, const char *pc_path) {
    FILE *f = fopen(asm_path, "r");
    if (!f) {
        return -1;
    }
    strtab lines = {0}, pc = {0};
    read_lines(f, &lines);
    fclose(f);

    int *mn_at = xmalloc((lines.n + 1) *
                         sizeof(int)); // per line: where its mnemonic starts (-1: no instruction)
    int *mn_len = xmalloc((lines.n + 1) * sizeof(int));
    int *ins_of =
        xmalloc((lines.n + 1) * sizeof(int)); // per line: its instruction index (-1: none)
    char *moved = xcalloc(lines.n + 1, 1);    // per line: 1 for the SET / PSH that moves
    int n = 0, ok = 1, removed = 0, made = 0;

    for (int ln = 0; ln < lines.n && ok; ln++) // as asm_jnz reads the lines
    {
        char *text = lines.s[ln];
        int end = (int)strlen(text);
        char *cm = strstr(text, "//");
        if (cm) {
            end = (int)(cm - text);
        }
        mn_at[ln] = ins_of[ln] = -1;
        int p = 0, t0 = -1, tl = 0;
        for (;;) {
            while (p < end && isspace((unsigned char)text[p])) {
                p++;
            }
            if (p >= end) {
                break;
            }
            int s = p;
            while (p < end && !isspace((unsigned char)text[p])) {
                p++;
            }
            if (text[s] != '@') {
                t0 = s;
                tl = p - s;
                break;
            }
        }
        if (t0 < 0 || text[t0] == '#') {
            continue;
        }
        if (isa_find(tok_of(text + t0, tl)) < 0) {
            ok = 0;
            break;
        }
        mn_at[ln] = t0;
        mn_len[ln] = tl;
        ins_of[ln] = n++;
    }
    if (!ok) {
        goto done;
    }

    // s: SET x or PSH, d: the division, z: its first slot, a NOP; three lines
    // in a row with no label on any (a jump to one of them would see the
    // order change) and no directive between them (#ITRAD, #TOAQUI mark a
    // line of their own). The division keeps the acc (#113), so the SET
    // stores and the PSH pushes the same value after it. A SET may not write
    // the word the division reads, and a PSH may not follow a stack form,
    // which pops the word the PSH pushed. The line before s may not be an
    // INC: the division's read would come right after it (asmcomp's rule).
    for (int s = 0; s + 2 < lines.n; s++) {
        int d = s + 1, z = s + 2;
        if (mn_at[s] < 0 || mn_at[d] < 0 || mn_at[z] < 0) {
            continue;
        }
        char ms[32], md[32], mz[32], os[256], od[256];
        snprintf(ms, sizeof(ms), "%.*s", mn_len[s], lines.s[s] + mn_at[s]);
        snprintf(md, sizeof(md), "%.*s", mn_len[d], lines.s[d] + mn_at[d]);
        snprintf(mz, sizeof(mz), "%.*s", mn_len[z], lines.s[z] + mn_at[z]);
        if (!asm_div_kind(md) || strcmp(mz, "NOP") != 0) {
            continue;
        }
        if (memchr(lines.s[s], '@', (size_t)mn_at[s]) ||
            memchr(lines.s[d], '@', (size_t)mn_at[d]) ||
            memchr(lines.s[z], '@', (size_t)mn_at[z])) {
            continue;
        }
        int is_stack = strcmp(isa[isa_find(md)].stk, "pop") == 0;
        if (strcmp(ms, "SET") == 0) {
            if (!line_operand(lines.s[s], mn_at[s], mn_len[s], os, sizeof(os))) {
                continue;
            }
            if (!is_stack && (!line_operand(lines.s[d], mn_at[d], mn_len[d], od, sizeof(od)) ||
                              strcmp(os, od) == 0)) {
                continue;
            }
        } else if (strcmp(ms, "PSH") != 0 || is_stack) {
            continue;
        }
        int b = s - 1; // the instruction before the SET / PSH
        while (b >= 0 && mn_at[b] < 0) {
            b--;
        }
        if (b >= 0) {
            char mb[32];
            snprintf(mb, sizeof(mb), "%.*s", mn_len[b], lines.s[b] + mn_at[b]);
            if (strcmp(mb, "INC") == 0 || strcmp(mb, "P_INC") == 0) {
                continue;
            }
        }
        moved[s] = 1;
        made++;
        s = z; // the next division starts after this one
    }
    if (made == 0) {
        goto done;
    }

    if (pc_path) {
        FILE *fp = fopen(pc_path, "r");
        if (fp) {
            read_lines(fp, &pc);
            fclose(fp);
        }
    }
    f = fopen(asm_path, "w");
    if (!f) {
        removed = -1;
        goto done;
    }
    for (int ln = 0; ln < lines.n; ln++) {
        if (moved[ln]) {
            fputs(lines.s[ln + 1], f);
            fputs(lines.s[ln], f);
            ln += 2;
            continue;
        } // d, s; the NOP leaves
        fputs(lines.s[ln], f);
    }
    fclose(f);
    if (pc.n > 0) // each instruction keeps its source line
    {
        f = fopen(pc_path, "w");
        if (f) {
            for (int ln = 0; ln < lines.n; ln++) {
                int i = ins_of[ln];
                if (i < 0 || i >= pc.n) {
                    continue;
                }
                if (!moved[ln]) {
                    fputs(pc.s[i], f);
                    continue;
                }
                if (i + 1 < pc.n) {
                    fputs(pc.s[i + 1], f);
                }
                fputs(pc.s[i], f);
                if (i + 2 < pc.n) {
                    removed++;
                }
                ln += 2;
            }
            fclose(f);
        }
    }
    printf(MSG_INFO_DIV_SLOT, made);

done:
    free(mn_at);
    free(mn_len);
    free(ins_of);
    free(moved);
    st_free(&lines);
    st_free(&pc);
    return removed;
}

int asm_passes(const char *asm_path, const char *pc_path, int which, void (*gone)(const char *name),
               int (*keep)(const char *name)) {
    int n, less = 0; // each pass: -1 on an I/O error, which counts nothing
    if ((which & ASM_P_FUSE) && (n = asm_fuse(asm_path, pc_path)) > 0) {
        less += n;
    }
    if ((n = asm_reach(asm_path, pc_path, 0)) > 0) {
        less += n;
    }
    if ((which & ASM_P_DIVK) && (n = asm_divk(asm_path, pc_path)) > 0) {
        less += n;
    }
    if ((n = asm_divseq(asm_path, pc_path)) > 0) {
        less -= n; // words added
    }
    if ((n = asm_unread(asm_path, pc_path, gone, keep)) > 0) {
        less += n;
    }
    if ((n = asm_callarg(asm_path, pc_path)) > 0) {
        less += n;
    }
    if ((n = asm_reach(asm_path, pc_path, 0)) > 0) {
        less += n; // a block the two above emptied: its jumps
    }
    if ((which & ASM_P_TAIL) && (n = asm_tail(asm_path, pc_path)) > 0) {
        less += n;
    }
    if ((n = asm_jnz(asm_path, pc_path)) > 0) {
        less += n; // (#78)
    }
    if ((n = asm_inc(asm_path, pc_path)) > 0) {
        less += n; // after the jumps settle (#203)
    }
    if ((n = asm_divslot(asm_path, pc_path)) > 0) {
        less += n; // when nothing moves any more (#113)
    }
    asm_share(asm_path);
    if ((n = asm_mltslot(asm_path, pc_path)) > 0) {
        less -= n; // words added: the slots of #PIPELN options 2 and 4 (#237, #240)
    }
    return less;
}
