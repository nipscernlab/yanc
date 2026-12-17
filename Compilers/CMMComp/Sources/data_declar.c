// ----------------------------------------------------------------------------
// variable declaration -------------------------------------------------------
// ----------------------------------------------------------------------------


// global includes
#include <string.h>
#include <stdlib.h>
#include  <stdio.h>
#include  <ctype.h>

// local includes
#include "../Headers/data_declar.h"
#include "../Headers/convert.h"
#include "../Headers/ast.h"
#include "../Headers/global.h"
#include "../Headers/stdlib.h"
#include "../Headers/functions.h"
#include "../Headers/symbols.h"
#include "../Headers/messages.h"
#include "../Headers/diag.h"
#include "../../common/xstr.h"
#include "../../common/asm_share.h"

// ----------------------------------------------------------------------------
// global variable definitions ------------------------------------------------
// ----------------------------------------------------------------------------


// ----------------------------------------------------------------------------
// standard declarations ------------------------------------------------------
// ----------------------------------------------------------------------------

// declares a variable (non-array)
void declare_var(int id)
{
    // consistency check ------------------------------------------------------

    check_name(id, 0);   // free in the .asm, not an instruction, not declared twice
    if (pctx.qual_tmp != SQ_NONE) fatal(MSG_ERR_QUAL_SCALAR, pctx.line_num+1, strip_fn_prefix(v_table[id].name));

    // update the variable status ---------------------------------------------

    v_table[id].type          = pctx.type_tmp;            // the variable type is stored in type_tmp (see flex when it finds int, float or comp)
    v_table[id].used          = 0;                   // just declared, so not used yet
    v_table[id].owner    = find_var(pctx.fname);     // record the function it belongs to

    // declare the imaginary part if comp -------------------------------------

    if (pctx.type_tmp > TY_FLOAT)
    {
        int idi              = get_img_id(id);
        v_table[idi].type          = TY_IMAG; // use type 4 for the imaginary part
        v_table[idi].used          = 0;
        v_table[idi].owner    = find_var(pctx.fname);
    }

    // register the variable in the log file ----------------------------------

    // save the function it belongs to
    const char *func = strcmp(pctx.fname,"")==0 ? "global" : pctx.fname;
    // save the data in the log file
    fprintf(ectx.f_log, "%s %s %d\n", func, strip_fn_prefix(v_table[id].name), pctx.type_tmp);
    // if comp, save the imaginary part too
    if (pctx.type_tmp == TY_COMP) fprintf(ectx.f_log, "%s %s_i 3\n", func, strip_fn_prefix(v_table[id].name));
}

// an array has 1 element or more, and fewer than 2^31: its size is no value
// of the word (Tests/cmm_nubits8), but the compiler counts it in an int
// (#108 A5, A6). Every size is checked here, before it is multiplied
static void array_size_check(int id_var, long long n)
{
    long long max = 2147483647LL;
    if (n < 1 || n > max)
        fatal(MSG_ERR_ARRAY_SIZE, pctx.line_num+1, strip_fn_prefix(v_table[id_var].name), n, max);
}

// ----------------------------------------------------------------------------
// static, const and the local arrays that share memory (#234) ----------------
// ----------------------------------------------------------------------------

// what a declaration gives an array: nothing, its values (between braces or
// from a file, loaded once with the memory) or a Dirac expression (computed
// by instructions, each time the declaration runs)
enum { ARR_INIT_NONE, ARR_INIT_VALUES, ARR_INIT_DIRAC };

// 1 when the array lives only during its function's call: a local of a
// function other than main, with neither static nor const. main's locals live
// the whole run (main is never called again), so they keep their own words
int arr_temp(int id)
{
    int f = v_table[id].owner;
    return v_table[id].dims > AR_NONE && v_table[id].qual == SQ_NONE
        && f >= 0 && strcmp(v_table[f].name, "main") != 0;
}

// records static / const on the array (both halves of a comp) and checks it
// against what the declaration gives it
static void arr_qual(int id_var, int init)
{
    int q = pctx.qual_tmp;
    const char *nm = strip_fn_prefix(v_table[id_var].name);
    v_table[id_var].qual = q;
    if (v_table[id_var].type == TY_COMP)
    {
        int idi = get_img_id(id_var);
        v_table[idi].qual  = q;
        v_table[idi].owner = v_table[id_var].owner;
    }
    if (q == SQ_CONST && init == ARR_INIT_NONE ) fatal(MSG_ERR_CONST_NO_VALUES, pctx.line_num+1, nm);
    if (q == SQ_CONST && init == ARR_INIT_DIRAC) fatal(MSG_ERR_CONST_DIRAC,     pctx.line_num+1, nm);
    // values loaded once, in an array whose words other functions reuse
    if (init == ARR_INIT_VALUES && arr_temp(id_var)) fatal(MSG_ERR_ARRAY_LOCAL_INIT, pctx.line_num+1, nm);
}

// Parse-time half of declare_arr_1d: v_table update + log / info messages.
// Called immediately so subsequent declarations can resolve this var.
static void declare_arr_1d_parse(int id_var, int id_arg, int id_fname, int init)
{
    check_name(id_var, 0);
    array_size_check(id_var, atoll(v_table[id_arg].name));

    v_table[id_var].type       = pctx.type_tmp;
    v_table[id_var].used       = 0;
    v_table[id_var].owner = find_var(pctx.fname);
    v_table[id_var].dims       = AR_1D;
    v_table[id_var].size       = atoi(v_table[id_arg].name);
    arr_qual(id_var, init);

    int type = pctx.type_tmp;

    const char *func = strcmp(pctx.fname,"")==0 ? "global" : pctx.fname;
    if (sim_arr == 1)
    {
                       fprintf(ectx.f_log, "%s %s   %d %s\n", func, strip_fn_prefix(v_table[id_var].name), pctx.type_tmp, v_table[id_arg].name);
        if (type == TY_COMP) fprintf(ectx.f_log, "%s %s_i %d %s\n", func, strip_fn_prefix(v_table[id_var].name), pctx.type_tmp, v_table[id_arg].name);
    }

    // for comp, mark the imaginary half as a 1D array too
    if (type == TY_COMP) {   // its size too: a constant index of either half is checked against it
        int idi = get_img_id(id_var);
        v_table[idi].dims = AR_1D;
        v_table[idi].size = v_table[id_var].size;
    }

    if (id_fname != -1)
        warn(MSG_INFO_ARRAY_FILE_INIT, v_table[id_fname].name, strip_fn_prefix(v_table[id_var].name), pctx.line_num+1);
    // the file is .mif content, loaded once: a local keeps state across calls
    // (said by static or const, which a local of a function other than main needs)
    if (id_fname != -1 && strcmp(pctx.fname, "") != 0 && v_table[id_var].qual == SQ_NONE)
        warn(MSG_WARN_ARRAY_FILE_LOCAL, pctx.line_num+1, strip_fn_prefix(v_table[id_var].name), v_table[id_fname].name);
}

// ----------------------------------------------------------------------------
// arrays initialized between braces: int v[4] = {1, 2, 3}; ---------------------
// ----------------------------------------------------------------------------
// The values are constants. They go into the data memory's .mif through a
// `#arrayd <name> <type> <size> <n> <values>` line (asmcomp), as a file does
// through `#arrays`: no instruction stores them, and the words not given are
// zero, as in C. Like a file, they are loaded with the memory, once: a local
// array with values is main's, static or const (arr_qual), keeps what the
// function wrote into it from one call to the next, and a reset does not
// bring the values back.

typedef struct ini_val { char *txt; int kind, row, col; } ini_val;

static ini_val *ini_v;                 // the list being read
static int      ini_n, ini_cap;
static int      ini_row = -1, ini_col; // the row being read (-1: outside inner braces)
static int      ini_rows;              // inner-brace rows read so far

typedef struct ini_arr { int id; char *re, *im; int n; struct ini_arr *next; } ini_arr;
static ini_arr *ini_done;              // per array: the values of its #arrayd

void ini_add(int id, int kind, int neg)
{
    if (ini_n == ini_cap) { ini_cap = ini_cap ? 2 * ini_cap : 64; ini_v = xrealloc(ini_v, ini_cap * sizeof(ini_val)); }
    const char *t = v_table[id].name;
    char *s = xmalloc(strlen(t) + 2);
    sprintf(s, "%s%s", neg ? "-" : "", t);
    ini_v[ini_n].txt  = s;
    ini_v[ini_n].kind = kind;
    ini_v[ini_n].row  = ini_row;
    ini_v[ini_n].col  = (ini_row >= 0) ? ini_col++ : -1;
    ini_n++;
}

void ini_row_open (void) { ini_row = ini_rows++; ini_col = 0; }
void ini_row_close(void) { ini_row = -1; }

// a comp constant "3+4i" / "-1.5-2i" as its two parts; an int or a float is
// all real
static void ini_split(const ini_val *v, char **re, char **im)
{
    if (v->kind != 3) { *re = xstrdup(v->txt); *im = xstrdup("0.0"); return; }
    cnum_split(v->txt, re, im);                 // a sign after an e is the exponent's
}

// check the list against the array (type, size, rows) and keep its values
static void ini_take(int id_var, int size, int cols)
{
    int type = v_table[id_var].type;
    const char *tname = (type == TY_INT) ? "int" : (type == TY_FLOAT) ? "float" : "comp";
    int maxpos = -1;
    for (int k = 0; k < ini_n; k++)
    {
        ini_val *v = &ini_v[k];
        if (v->kind > type) fatal(MSG_ERR_ARRAY_INI_TYPE, pctx.line_num+1, strip_fn_prefix(v_table[id_var].name), tname, v->txt);
        int pos;
        if (ini_rows > 0)                        // rows between inner braces: a 2D array, every value in a row
        {
            if (cols == 0) fatal(MSG_ERR_ARRAY_INI_1D, pctx.line_num+1, strip_fn_prefix(v_table[id_var].name));
            if (v->row < 0 || v->col >= cols)
                fatal(MSG_ERR_ARRAY_INI_ROWS, pctx.line_num+1, strip_fn_prefix(v_table[id_var].name), cols);
            pos = v->row * cols + v->col;
        }
        else pos = k;
        if (pos >= size) fatal(MSG_ERR_ARRAY_INI_COUNT, pctx.line_num+1, strip_fn_prefix(v_table[id_var].name), size, pos + 1);
        if (pos > maxpos) maxpos = pos;
    }

    int n = maxpos + 1;
    char **re = xcalloc(n + 1, sizeof(char *)), **im = xcalloc(n + 1, sizeof(char *));
    size_t lr = 1, li = 1;
    for (int k = 0; k < ini_n; k++)
    {
        int pos = (ini_rows > 0) ? ini_v[k].row * cols + ini_v[k].col : k;
        ini_split(&ini_v[k], &re[pos], &im[pos]);   // a literal and its sign
    }
    const char *zero = (type == TY_INT) ? "0" : "0.0";
    for (int p = 0; p < n; p++) { lr += strlen(re[p] ? re[p] : zero) + 1; li += strlen(im[p] ? im[p] : "0.0") + 1; }

    ini_arr *a = xcalloc(1, sizeof(ini_arr));
    a->id = id_var; a->n = n;
    a->re = xmalloc(lr); a->im = xmalloc(li);
    char *pr = a->re, *pi = a->im;         // where the next value goes: one pass, not strcat (#94 K)
    for (int p = 0; p < n; p++)
    {
        const char *r = re[p] ? re[p] : zero, *i = im[p] ? im[p] : "0.0";
        size_t kr = strlen(r), ki = strlen(i);
        *pr++ = ' '; memcpy(pr, r, kr); pr += kr;
        *pi++ = ' '; memcpy(pi, i, ki); pi += ki;
        free(re[p]); free(im[p]);
    }
    *pr = *pi = '\0';
    free(re); free(im);
    a->next = ini_done; ini_done = a;

    for (int k = 0; k < ini_n; k++) free(ini_v[k].txt);
    ini_n = 0; ini_rows = 0; ini_row = -1;

    if (strcmp(pctx.fname, "") != 0 && v_table[id_var].qual == SQ_NONE) warn(MSG_WARN_ARRAY_INI_LOCAL, pctx.line_num+1, strip_fn_prefix(v_table[id_var].name));
}

// the #arrayd line(s) of an array initialized between braces; 0 if it is not one
static int ini_emit(int id_var, int size)
{
    ini_arr *a = ini_done;
    while (a && a->id != id_var) a = a->next;
    if (!a) return 0;
    int type = v_table[id_var].type;
    if (type == TY_COMP)
    {
        add_sinst(0, "#arrayd %s 3 %d %d%s\n", v_table[id_var].name,             size, a->n, a->re);
        add_sinst(0, "#arrayd %s 4 %d %d%s\n", sym(get_img_id(id_var))->name, size, a->n, a->im);
    }
    else add_sinst(0, "#arrayd %s %d %d %d%s\n", v_table[id_var].name, type, size, a->n, a->re);
    return 1;
}

// Walker-time half: only the `#array` / `#arrays` directives.
void declare_arr_1d_emit(int id_var, int id_arg, int id_fname)
{
    int type = v_table[id_var].type;

    if (ini_emit(id_var, atoi(v_table[id_arg].name))) return;
    if (arr_temp(id_var)) {ovl_add(id_var, atoi(v_table[id_arg].name)); return;}   // a word of __ovl (ovl_finish)

    if (type == TY_INT)
    {
        if (id_fname == -1) add_sinst(0, "#array %s 1 %s\n",     v_table[id_var].name, v_table[id_arg].name);
        else                add_sinst(0, "#arrays %s 1 %s %s\n", v_table[id_var].name, v_table[id_arg].name, v_table[id_fname].name);
    }
    else if (type == TY_FLOAT)
    {
        if (id_fname == -1) add_sinst(0, "#array %s 2 %s\n",     v_table[id_var].name, v_table[id_arg].name);
        else                add_sinst(0, "#arrays %s 2 %s %s\n", v_table[id_var].name, v_table[id_arg].name, v_table[id_fname].name);
    }
    else if (type == TY_COMP)
    {
        int idi = get_img_id(id_var);
        if (id_fname == -1)
        {
            add_sinst(0, "#array %s 3 %s\n", v_table[id_var].name, v_table[id_arg].name);
            add_sinst(0, "#array %s 4 %s\n", v_table[idi].name,    v_table[id_arg].name);
        }
        else
        {
            add_sinst(0, "#arrays %s 3 %s %s\n", v_table[id_var].name, v_table[id_arg].name, v_table[id_fname].name);
            add_sinst(0, "#arrays %s 4 %s %s\n", v_table[idi].name,    v_table[id_arg].name, v_table[id_fname].name);
        }
    }
}

// Public entry: parse-time work + defer the directive emit via STMT_DECLAR_ARR_1D.
void declare_arr_1d(int id_var, int id_arg, int id_fname)
{
    declare_arr_1d_parse(id_var, id_arg, id_fname, id_fname == -1 ? ARR_INIT_NONE : ARR_INIT_VALUES);
    stmt_append(stmt_declar_arr_1d(id_var, id_arg, id_fname));
}

// Parse-time half of declare_arr_2d.
static void declare_arr_2d_parse(int id_var, int id_x, int id_y, int id_fname, int init)
{
    check_name(id_var, 0);
    long long rows = atoll(v_table[id_x].name), cols = atoll(v_table[id_y].name);
    array_size_check(id_var, rows < 1 || cols < 1 ? 0 : rows * cols);

    v_table[id_var].type       = pctx.type_tmp;
    v_table[id_var].used       = 0;
    v_table[id_var].owner = find_var(pctx.fname);
    v_table[id_var].dims       = AR_2D;
    v_table[id_var].size       = atoi(v_table[id_x].name);
    v_table[id_var].cols = atoi(v_table[id_y].name);
    arr_qual(id_var, init);

    int type = pctx.type_tmp;

    if (type == TY_COMP) {   // comp imag also 2D, of the same shape
        int idi = get_img_id(id_var);
        v_table[idi].dims = AR_2D;
        v_table[idi].size = v_table[id_var].size;
        v_table[idi].cols = v_table[id_var].cols;
    }

    if (id_fname != -1)
        warn(MSG_INFO_ARRAY_FILE_INIT, v_table[id_fname].name, strip_fn_prefix(v_table[id_var].name), pctx.line_num+1);
    // the file is .mif content, loaded once: a local keeps state across calls
    // (said by static or const, which a local of a function other than main needs)
    if (id_fname != -1 && strcmp(pctx.fname, "") != 0 && v_table[id_var].qual == SQ_NONE)
        warn(MSG_WARN_ARRAY_FILE_LOCAL, pctx.line_num+1, strip_fn_prefix(v_table[id_var].name), v_table[id_fname].name);
}

// Walker-time half: the `#array` directive.
void declare_arr_2d_emit(int id_var, int id_x, int id_y, int id_fname)
{
    int type = v_table[id_var].type;
    int size = atoi(v_table[id_x].name) * atoi(v_table[id_y].name);

    if (ini_emit(id_var, size)) return;
    if (arr_temp(id_var)) {ovl_add(id_var, size); return;}                          // a word of __ovl (ovl_finish)

    if (type == TY_INT)
    {
        if (id_fname == -1) add_sinst(0, "#array %s 1 %d\n",     v_table[id_var].name, size);
        else                add_sinst(0, "#arrays %s 1 %d %s\n", v_table[id_var].name, size, v_table[id_fname].name);
    }
    else if (type == TY_FLOAT)
    {
        if (id_fname == -1) add_sinst(0, "#array %s 2 %d\n",     v_table[id_var].name, size);
        else                add_sinst(0, "#arrays %s 2 %d %s\n", v_table[id_var].name, size, v_table[id_fname].name);
    }
    else if (type == TY_COMP)
    {
        int idi = get_img_id(id_var);
        if (id_fname == -1)
        {
            add_sinst(0, "#array %s 3 %d\n", v_table[id_var].name, size);
            add_sinst(0, "#array %s 4 %d\n", v_table[idi].name,    size);
        }
        else
        {
            add_sinst(0, "#arrays %s 3 %d %s\n", v_table[id_var].name, size, v_table[id_fname].name);
            add_sinst(0, "#arrays %s 4 %d %s\n", v_table[idi].name,    size, v_table[id_fname].name);
        }
    }
    // no helper variable: 2D index flattening multiplies by the row size as
    // a constant (MLT <cols>), so the declaration emits no instruction
}

// Public entry.
void declare_arr_2d(int id_var, int id_x, int id_y, int id_fname)
{
    declare_arr_2d_parse(id_var, id_x, id_y, id_fname, id_fname == -1 ? ARR_INIT_NONE : ARR_INIT_VALUES);
    stmt_append(stmt_declar_arr_2d(id_var, id_x, id_y, id_fname));
}

// int v[4] = {1, 2, 3};
void declare_arr_1d_ini(int id_var, int id_arg)
{
    declare_arr_1d_parse(id_var, id_arg, -1, ARR_INIT_VALUES);
    ini_take(id_var, atoi(v_table[id_arg].name), 0);
    stmt_append(stmt_declar_arr_1d(id_var, id_arg, -1));
}

// int m[2][3] = {{1, 2, 3}, {4, 5, 6}};  or  = {1, 2, 3, 4, 5, 6};
void declare_arr_2d_ini(int id_var, int id_x, int id_y)
{
    declare_arr_2d_parse(id_var, id_x, id_y, -1, ARR_INIT_VALUES);
    ini_take(id_var, atoi(v_table[id_x].name) * atoi(v_table[id_y].name), atoi(v_table[id_y].name));
    stmt_append(stmt_declar_arr_2d(id_var, id_x, id_y, -1));
}

// ----------------------------------------------------------------------------
// array declarations initialized with Dirac notation -------------------------
// ----------------------------------------------------------------------------

// declares a 1D array with a Dirac expression, e.g. float v[4] # |M|u>;
// Parse-time work is identical to a plain `float v[N]` declaration; the
// walker (STMT_DECLAR_DIRAC case in ast.c) emits the #array directive and
// then the expression, as an assignment v # ...; would.
void declare_dirac(int id_name, int id_N, expr_node *rhs)
{
    declare_arr_1d_parse(id_name, id_N, -1, ARR_INIT_DIRAC);
    stmt_append(stmt_declar_dirac(id_name, id_N, rhs));
}

// ----------------------------------------------------------------------------
// the local arrays that share memory (#234, #236) ----------------------------
// ----------------------------------------------------------------------------
// The walker hands over each array that lives only during its function's
// call (arr_temp) instead of writing its #array, and every instruction it
// emits passes through ovl_note: where each such array is read and written,
// the loops (a backward jump: C± has no goto, so these are its only ones)
// and the calls. Once the walk is over, ovl_finish packs the arrays into one
// area, __ovl, giving two arrays the same words only when they are never in
// use at the same time.
//
// An array is in use just before instruction p when a write can reach p (a
// write before p, or in a loop around p) and a read can follow it (a read at
// p or after, or in a loop around p). Two arrays of one function conflict
// when both are in use before one same instruction. An array of f in use at
// a call of g conflicts with every array of g and of the functions g calls,
// down the chain (live_at: what is in use while g runs). No recursion
// (check_rec ran first), so the calls form no cycle and live_at settles.
//
// The #PRACA restart point is in main, and the itr pulse empties both stacks
// (interrupt.c): a function it interrupts never resumes, so the interrupt adds
// no function that runs alongside another.

typedef struct { int id, size; } ovl_arr;
static ovl_arr *ovl;          // the arrays, in the order the walker met them
static int      ovl_n, ovl_cap;
static int     *ovl_off;      // per array: its first word in __ovl
static int      ovl_top;      // words of __ovl

// what ovl_note records, by instruction position (ovl_pos counts the
// instructions in the order the walker emits them)
typedef struct { int pos, fid, id, write; } ovl_acc;   // id: the array (either half of a comp)
typedef struct { int pos, fid, to; } ovl_jmp;           // to: the label's index in ovl_lab
typedef struct { int pos, fid, callee; } ovl_cal;
static ovl_acc *o_acc; static int o_nacc, o_cacc;
static ovl_jmp *o_jmp; static int o_njmp, o_cjmp;
static ovl_cal *o_cal; static int o_ncal, o_ccal;
static char   **o_lab; static int *o_labpos; static int o_nlab, o_clab;
static int      ovl_pos;
static int     *o_first, *o_last;                      // per function: its first and last position

#define OVL_GROW(a, n, c) do { if ((n) == (c)) { (c) = (c) ? 2 * (c) : 64; (a) = xrealloc((a), (size_t)(c) * sizeof(*(a))); } } while (0)

static int ovl_label(const char *name)
{
    for (int i = 0; i < o_nlab; i++) if (strcmp(o_lab[i], name) == 0) return i;
    OVL_GROW(o_lab, o_nlab, o_clab);
    o_labpos = xrealloc(o_labpos, (size_t)o_clab * sizeof(int));
    o_lab[o_nlab] = xstrdup(name);
    o_labpos[o_nlab] = -1;
    return o_nlab++;
}

// an instruction reaching the .asm through an array name: LDI, STI, ILI,
// ISI and the constant-offset forms (_V)
static int ovl_arr_mn(const char *mn)
{
    size_t n = strlen(mn);
    return strstr(mn, "LDI") || strstr(mn, "STI") || strstr(mn, "ILI") || strstr(mn, "ISI")
        || (n > 2 && strcmp(mn + n - 2, "_V") == 0);
}

// the next word of *s (cut in place), NULL at the end
static char *ovl_word(char **s)
{
    while (**s && isspace((unsigned char)**s)) (*s)++;
    if (!**s) return NULL;
    char *w = *s;
    while (**s && !isspace((unsigned char)**s)) (*s)++;
    if (**s) *(*s)++ = '\0';
    return w;
}

void ovl_note(const char *text)
{
    char *s = xstrdup(text), *rest = s;
    char *tok = ovl_word(&rest);
    while (tok && tok[0] == '@')
    {
        int li = ovl_label(tok + 1);              // first: it may move o_labpos
        o_labpos[li] = ovl_pos;
        tok = ovl_word(&rest);
    }
    if (!tok || tok[0] == '#' || !asm_is_mnemonic(tok)) { free(s); return; }   // a label alone, a directive

    int fid = ectx.emit_fid;
    char *opd = ovl_word(&rest);
    if (fid >= 0 && opd)
    {
        if (strcmp(tok, "JMP") == 0 || strcmp(tok, "JIZ") == 0 || strcmp(tok, "JNZ") == 0)
        {
            OVL_GROW(o_jmp, o_njmp, o_cjmp);
            o_jmp[o_njmp++] = (ovl_jmp){ovl_pos, fid, ovl_label(opd)};
        }
        else if (strcmp(tok, "CAL") == 0)
        {
            int g = find_var(opd);                       // -1: a routine of the library
            if (g >= 0) { OVL_GROW(o_cal, o_ncal, o_ccal); o_cal[o_ncal++] = (ovl_cal){ovl_pos, fid, g}; }
        }
        else if (ovl_arr_mn(tok) && (isalpha((unsigned char)opd[0]) || opd[0] == '_'))
        {
            int id = find_var(opd);
            if (id >= 0 && arr_temp(id))
            {
                OVL_GROW(o_acc, o_nacc, o_cacc);
                o_acc[o_nacc++] = (ovl_acc){ovl_pos, fid, id, asm_writes_data(tok)};
            }
        }
    }
    if (fid >= 0)
    {
        if (!o_first) { o_first = xmalloc((size_t)v_count * sizeof(int)); o_last = xmalloc((size_t)v_count * sizeof(int));
                        for (int i = 0; i < v_count; i++) o_first[i] = o_last[i] = -1; }
        if (o_first[fid] < 0) o_first[fid] = ovl_pos;
        o_last[fid] = ovl_pos;
    }
    ovl_pos++;
    free(s);
}

void ovl_add(int id_var, int size)
{
    for (int k = 0; k < ovl_n; k++) if (ovl[k].id == id_var) return;
    OVL_GROW(ovl, ovl_n, ovl_cap);
    ovl[ovl_n].id   = id_var;
    ovl[ovl_n].size = size;
    ovl_n++;
}

// words of an array: a comp has two halves, name and name_i, one after the other
static int ovl_words(int k) { return ovl[k].size * (v_table[ovl[k].id].type == TY_COMP ? 2 : 1); }

// the array of ovl an access names (either half of a comp), -1 if none
static int ovl_of(int id)
{
    for (int k = 0; k < ovl_n; k++)
        if (ovl[k].id == id || (v_table[ovl[k].id].type == TY_COMP && get_img_id(ovl[k].id) == id)) return k;
    return -1;
}

// __ovl, then where each array starts in it (the halves of a comp: types 3 and 4, as #array)
static void ovl_put(FILE *f)
{
    fprintf(f, "#array __ovl 1 %d\n", ovl_top);
    for (int k = 0; k < ovl_n; k++)
    {
        int id = ovl[k].id, type = v_table[id].type;
        if (type == TY_COMP)
        {
            fprintf(f, "#arrayo %s 3 %d __ovl %d\n", v_table[id].name,              ovl[k].size, ovl_off[k]);
            fprintf(f, "#arrayo %s 4 %d __ovl %d\n", sym(get_img_id(id))->name,  ovl[k].size, ovl_off[k] + ovl[k].size);
        }
        else fprintf(f, "#arrayo %s %d %d __ovl %d\n", v_table[id].name, type, ovl[k].size, ovl_off[k]);
    }
}

void ovl_finish(const char *asm_file)
{
    if (ovl_n == 0) return;
    int n = ovl_n;

    // per array: its function, and the positions where it is in use --------
    int  *own = xmalloc((size_t)n * sizeof(int));
    char **use = xcalloc((size_t)n, sizeof(char *));   // use[k][p - first]: in use just before p
    for (int k = 0; k < n; k++)
    {
        int f = own[k] = v_table[ovl[k].id].owner;
        if (!o_first || o_first[f] < 0) continue;      // never emitted: in use nowhere
        int lo = o_first[f], hi = o_last[f], len = hi - lo + 2;
        use[k] = xcalloc((size_t)len, 1);
        for (int p = lo; p <= hi + 1; p++)
        {
            int born = 0, need = 0;
            for (int a = 0; a < o_nacc; a++)
            {
                if (ovl_of(o_acc[a].id) != k) continue;
                int q = o_acc[a].pos, around = 0;
                for (int j = 0; j < o_njmp && !around; j++)        // a loop around both p and q
                {
                    int h = o_labpos[o_jmp[j].to], e = o_jmp[j].pos;
                    around = o_jmp[j].fid == f && h >= 0 && h <= e && h <= p && p <= e && h <= q && q <= e;
                }
                if ( o_acc[a].write && (q <  p || around)) born = 1;
                if (!o_acc[a].write && (q >= p || around)) need = 1;
            }
            use[k][p - lo] = born && need;
        }
    }

    // what is in use while each function runs (live_at[g][k]) ----------------
    char *live_at = xcalloc((size_t)v_count * n, 1);
    for (int changed = 1; changed; )
    {
        changed = 0;
        for (int c = 0; c < o_ncal; c++)
        {
            int f = o_cal[c].fid, g = o_cal[c].callee, p = o_cal[c].pos;
            for (int k = 0; k < n; k++)
            {
                int in = live_at[(size_t)f * n + k]
                      || (own[k] == f && use[k] && use[k][p - o_first[f]]);
                if (in && !live_at[(size_t)g * n + k]) { live_at[(size_t)g * n + k] = 1; changed = 1; }
            }
        }
    }

    // two arrays conflict when they can be in use at the same time -----------
    char *clash = xcalloc((size_t)n * n, 1);
    for (int a = 0; a < n; a++)
        for (int b = a + 1; b < n; b++)
        {
            int c = 0;
            if (own[a] == own[b])
            {
                int f = own[a];
                if (use[a] && use[b])
                    for (int p = 0; p <= o_last[f] - o_first[f] + 1 && !c; p++) c = use[a][p] && use[b][p];
            }
            else c = live_at[(size_t)own[b] * n + a] || live_at[(size_t)own[a] * n + b];
            clash[a * n + b] = clash[b * n + a] = (char)c;
        }

    // the largest first, each at the lowest offset clear of those it clashes with
    int *ord = xmalloc((size_t)n * sizeof(int)), *placed = xcalloc((size_t)n, sizeof(int));
    for (int k = 0; k < n; k++) ord[k] = k;
    for (int i = 1; i < n; i++)                         // stable: the walker's order among equals
        for (int j = i; j > 0 && ovl_words(ord[j]) > ovl_words(ord[j - 1]); j--)
        { int t = ord[j]; ord[j] = ord[j - 1]; ord[j - 1] = t; }
    ovl_off = xmalloc((size_t)n * sizeof(int));
    int sum = 0;
    ovl_top = 0;
    for (int i = 0; i < n; i++)
    {
        int k = ord[i], w = ovl_words(k), o = 0;
        for (int moved = 1; moved; )
        {
            moved = 0;
            for (int j = 0; j < n; j++)
                if (placed[j] && clash[k * n + j] && o < ovl_off[j] + ovl_words(j) && ovl_off[j] < o + w)
                { o = ovl_off[j] + ovl_words(j); moved = 1; }
        }
        ovl_off[k] = o; placed[k] = 1;
        sum += w;
        if (o + w > ovl_top) ovl_top = o + w;
    }

    asm_after_prname(asm_file, ovl_put);
    warn(MSG_INFO_OVL_TOTAL, ovl_top, sum);

    for (int k = 0; k < n; k++) free(use[k]);
    free(use); free(own); free(live_at); free(clash); free(ord); free(placed);
    free(ovl_off); free(ovl);
    ovl = NULL; ovl_off = NULL; ovl_n = ovl_cap = 0;
}
