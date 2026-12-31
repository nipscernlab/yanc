// ----------------------------------------------------------------------------
// leancomp -- the dedicated circuit of a SAPHO program (#266) ------------------
// ----------------------------------------------------------------------------
// It reads the processor asmcomp generated -- the parameters of <name>.v, the
// two memories and data_map.txt (where each array is) -- and writes
// <name>_lean.v: a state machine with the registers, the memories and the
// operators the program needs, and no processor. Each output port receives
// the same values in the same order, and each input port is read the same
// number of times in the same order; the cycles between them change.
//
// What each instruction does is Scripts/iss/sapho_iss.c's, which comes from
// Compilers/common/isa.tsv. The steps:
//
//   1. decode the instruction memory, cut it into blocks at the jumps;
//   2. run each block symbolically: the accumulator, the data stack and the
//      variables become a graph of operations, and what is left are the
//      block's effects (a variable written, an array word written, an input
//      read, an output, a word on a link, a burst) and its jump;
//   3. find the arrays the program only shifts, which become circular
//      buffers, and the bits each variable needs;
//   4. give each operation a step of its block: operations chain in one
//      step while their delay fits (--chain), an array has one read and one
//      write a step, the multiplier and SAPHO's arithmetic unit (the float
//      operations and the divisions) one operation a step, the inputs and
//      outputs keep their order, one a step, and a wait for a link or a
//      burst has a step to itself;
//   5. write the Verilog: a state per step.
//
// ASSUMED: an array index stays inside its array, and a pointer inside the
// object whose address was taken. The processor has one data memory, so an
// index past the end reaches the next variable; here each array is a memory
// of its own, and what pointers reach is another.
//
// The Verilog is written in a small fixed subset (wires with one expression,
// registers, one clocked block with a case, trees of ternaries by state), so
// that another tool can turn it into VHDL: vhdlcomp (docs/design/vhdl.md),
// which stops at what it does not know, so a new construct here is one there.
// ----------------------------------------------------------------------------

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "../Headers/messages.h"
#include "../../yanc_version.h"
#include "../../common/yanc_lang.h"
#include "../../common/console_utf8.h"
#include "../../common/exe_dir.h"
#include "../../common/ck_step.h"
#include "../../common/sarif.h"

typedef int64_t  i64;
typedef uint64_t u64;

int lang_en = 1;

static void fatal(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    sarif_sentence("error", NULL, fmt, ap);      // no file: it is about the processor, not a line of a text
    va_end(ap);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    exit(EXIT_FAILURE);
}

static void *zalloc(size_t n)
{
    void *p = calloc(1, n ? n : 1);
    if (!p) { fprintf(stderr, "leancomp: out of memory\n"); exit(EXIT_FAILURE); }
    return p;
}

static void *xgrow(void *p, size_t n)
{
    p = realloc(p, n ? n : 1);
    if (!p) { fprintf(stderr, "leancomp: out of memory\n"); exit(EXIT_FAILURE); }
    return p;
}

// ----------------------------------------------------------------------------
// the processor read -----------------------------------------------------------
// ----------------------------------------------------------------------------

static int NU = 32, NBOPER = 9, MDATAS = 64, MINSTS = 64, SDEPTH = 8, DDEPTH = 8;
static int FFTSIZ = 3, ITRADD = 0, PIPELN = 0, CKSTEP = 1, NLINK = 0, NBMANT = 23, NBEXPO = 8, FROUND = 0;
static i64 NUGAIN = 128;
static u64 TOMS = 0, CADS = 0, LSYNC = 0;      // the links (bit k: link k), from the top
#define BIT(m, k) ((int)(((m) >> (k)) & 1))
static int PIN_TMB = 0, PIN_CDB = 0;           // the top has the link bursts' pins (toma_vld, cade_vld_k)
static int NIN = 0, NOUT = 0;       // input and output ports of the top (0: the top has no such pins)
static u64 MASK;
static u64 *imem, *dmem;
static char *prname, *prdir;        // the processor's name and folder

static int clog2(int n) { int b = 0; while ((1 << b) < n) b++; return b; }

static char *slurp(const char *path, int must)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *b;
    if (!f) { if (must) fatal(MSG_LEAN_ERR_OPEN, path); return NULL; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    b = zalloc((size_t)n + 1);
    if (fread(b, 1, (size_t)n, f) != (size_t)n) fatal(MSG_LEAN_ERR_OPEN, path);
    b[n] = 0; fclose(f);
    return b;
}

// ".NAME(value)" in the generated top; 1 when found
static int vparam(const char *text, const char *name, long *v)
{
    char key[64];
    const char *p;
    snprintf(key, sizeof key, ".%s(", name);
    p = strstr(text, key);
    if (!p) return 0;
    *v = strtol(p + strlen(key), NULL, 10);
    return 1;
}

// ".NAME(<n>'b<bits>)" in the generated top: the bits as a mask, 0 when absent
static u64 vbits(const char *text, const char *name)
{
    char key[64];
    const char *p;
    u64 m = 0;
    snprintf(key, sizeof key, ".%s(", name);
    p = strstr(text, key);
    if (!p) return 0;
    p = strchr(p, '\'');
    if (!p || p[1] != 'b') return 0;
    for (p += 2; *p == '0' || *p == '1'; p++) m = (m << 1) | (u64)(*p - '0');
    return m;
}

// "output [N:0] <pin>" in the top's port list: N + 1, or 0 without the pin
static int vport(const char *text, const char *pin)
{
    const char *end = strstr(text, ");"), *p = text;
    size_t n = strlen(pin);
    while ((p = strstr(p, "output [")) != NULL && p < end) {
        const char *q = strchr(p, ']');
        long hi = strtol(p + 8, NULL, 10);
        if (!q) break;
        q++; while (*q == ' ') q++;
        if (strncmp(q, pin, n) == 0 && (q[n] == ',' || q[n] == ')' || q[n] == '\n' || q[n] == '\r' || q[n] == ' ')) return (int)hi + 1;
        p = q;
    }
    return 0;
}

// a .mif: one binary word a line; *count gets how many
static u64 *read_mif(const char *path, int *count)
{
    char *t = slurp(path, 1), *p = t;
    int cap = 256, n = 0;
    u64 *m = zalloc((size_t)cap * sizeof *m);
    while (*p) {
        u64 w = 0;
        int any = 0;
        while (*p == '0' || *p == '1') { w = (w << 1) | (u64)(*p - '0'); p++; any = 1; }
        if (any) { if (n == cap) { cap *= 2; m = xgrow(m, (size_t)cap * sizeof *m); } m[n++] = w; }
        while (*p && *p != '0' && *p != '1') p++;
    }
    free(t);
    *count = n;
    return m;
}

// a word, up to 64 bits, is held in a u64 with the bits above it at zero; sx is
// its signed value, and wd the word of a value (an i128 where 64 bits may not do)
typedef __int128 i128;
static i64 sx(u64 w) { return (i64)(w << (64 - NU)) >> (64 - NU); }
static u64 wd(i128 v) { return (u64)v & MASK; }

// ----------------------------------------------------------------------------
// the instruction set (the numbers of Compilers/common/isa.tsv) ----------------
// ----------------------------------------------------------------------------

enum {
    NOP = 0, LOD, P_LOD, LDI, ILI, SET, SET_P, STI, ISI, PSH, POP, INN, F_INN, P_INN, PF_INN, OUT,
    JMP, JIZ, JNZ, CAL, RET, TOM, CAD, ADD, S_ADD, MLT, S_MLT, DIV, S_DIV, MOD, S_MOD, SGN, S_SGN,
    F_ADD, SF_ADD, F_SU1, F_SU2, SF_SU1, SF_SU2, F_MLT, SF_MLT, F_DIV, SF_DIV, F_SGN, SF_SGN,
    F_SCL, SF_SCL, NEG, NEG_M, P_NEG_M, ABS, ABS_M, P_ABS_M, PST, PST_M, P_PST_M, NRM, NRM_M,
    P_NRM_M, INV, INV_M, P_INV_M, LIN, LIN_M, P_LIN_M, F_NEG, F_NEG_M, PF_NEG_M, F_ABS, F_ABS_M,
    PF_ABS_M, F_PST, F_PST_M, PF_PST_M, F_ROT, XPO, XPO_M, I2F, I2F_M, P_I2F_M, F2I, F2I_M,
    P_F2I_M, AND, S_AND, ORR, S_ORR, XOR, S_XOR, LAN, S_LAN, LOR, S_LOR, LES, S_LES, GRE, S_GRE,
    EQU, S_EQU, F_LES, SF_LES, F_GRE, SF_GRE, SHL, S_SHL, SHR, S_SHR, SRS, S_SRS, INC, P_INC,
    QUO, REM, F_QUO, MLH, S_MLH, BOT, BIN, TMB, CDB, NOPCODES
};

static const char *const MNE[NOPCODES] = {
    "NOP", "LOD", "P_LOD", "LDI", "ILI", "SET", "SET_P", "STI", "ISI", "PSH", "POP", "INN", "F_INN", "P_INN", "PF_INN", "OUT",
    "JMP", "JIZ", "JNZ", "CAL", "RET", "TOM", "CAD", "ADD", "S_ADD", "MLT", "S_MLT", "DIV", "S_DIV", "MOD", "S_MOD", "SGN", "S_SGN",
    "F_ADD", "SF_ADD", "F_SU1", "F_SU2", "SF_SU1", "SF_SU2", "F_MLT", "SF_MLT", "F_DIV", "SF_DIV", "F_SGN", "SF_SGN",
    "F_SCL", "SF_SCL", "NEG", "NEG_M", "P_NEG_M", "ABS", "ABS_M", "P_ABS_M", "PST", "PST_M", "P_PST_M", "NRM", "NRM_M",
    "P_NRM_M", "INV", "INV_M", "P_INV_M", "LIN", "LIN_M", "P_LIN_M", "F_NEG", "F_NEG_M", "PF_NEG_M", "F_ABS", "F_ABS_M",
    "PF_ABS_M", "F_PST", "F_PST_M", "PF_PST_M", "F_ROT", "XPO", "XPO_M", "I2F", "I2F_M", "P_I2F_M", "F2I", "F2I_M",
    "P_F2I_M", "AND", "S_AND", "ORR", "S_ORR", "XOR", "S_XOR", "LAN", "S_LAN", "LOR", "S_LOR", "LES", "S_LES", "GRE", "S_GRE",
    "EQU", "S_EQU", "F_LES", "SF_LES", "F_GRE", "SF_GRE", "SHL", "S_SHL", "SHR", "S_SHR", "SRS", "S_SRS", "INC", "P_INC",
    "QUO", "REM", "F_QUO", "MLH", "S_MLH", "BOT", "BIN", "TMB", "CDB"
};

// the operations of the graph: an instruction without its P_, S_ or _M, which
// only say where the operands come from. FFTREV and none other is not an opcode
enum { O_FFTREV = NOPCODES, O_QUO, O_REM, O_FQUO };

// how an instruction takes its operands
enum { F_NONE, F_BIN_M, F_BIN_S, F_UN_A, F_UN_M, F_UN_PM };

// the form of a one- or two-operand instruction, and its operation
static int op_form(int op, int *base)
{
    switch (op) {
    case ADD: case MLT: case SGN: case AND: case ORR: case XOR: case LAN: case LOR: case LES: case GRE:
    case EQU: case SHL: case SHR: case SRS: case MLH:
        *base = op; return F_BIN_M;
    case S_ADD: case S_MLT: case S_SGN: case S_AND: case S_ORR: case S_XOR: case S_LAN: case S_LOR:
    case S_LES: case S_GRE: case S_EQU: case S_SHL: case S_SHR: case S_SRS: case S_MLH:
        *base = op - 1; return F_BIN_S;
    case NEG: case ABS: case PST: case NRM: case INV: case LIN:
        *base = op; return F_UN_A;
    case NEG_M: case ABS_M: case PST_M: case NRM_M: case INV_M: case LIN_M:
        *base = op - 1; return F_UN_M;
    case P_NEG_M: case P_ABS_M: case P_PST_M: case P_NRM_M: case P_INV_M: case P_LIN_M:
        *base = op - 2; return F_UN_PM;
    // float
    case F_ADD: case F_SU1: case F_SU2: case F_MLT: case F_SGN: case F_SCL: case F_LES: case F_GRE:
        *base = op; return F_BIN_M;
    case SF_ADD: case SF_MLT: case SF_SGN: case SF_SCL: case SF_LES: case SF_GRE:
        *base = op - 1; return F_BIN_S;
    case SF_SU1: case SF_SU2:
        *base = op - 2; return F_BIN_S;
    case F_NEG: case F_ABS: case F_PST: case F_ROT: case XPO: case I2F: case F2I:
        *base = op; return F_UN_A;
    case F_NEG_M: case F_ABS_M: case F_PST_M: case XPO_M: case I2F_M: case F2I_M:
        *base = op - 1; return F_UN_M;
    case PF_NEG_M: case PF_ABS_M: case PF_PST_M: case P_I2F_M: case P_F2I_M:
        *base = op - 2; return F_UN_PM;
    }
    return F_NONE;
}

// An operation the circuit leaves to SAPHO's own arithmetic unit (ula.v,
// copied into the file): the float ones and the divisions, so that every
// result is the processor's bit for bit. Returns the unit's operation
// number (instr_dec.v), 0 for an operation written here; *start gets the
// number a division gives the unit when it starts, *lat the steps from
// there to its result.
static int HAS_IDIV;      // the program has an integer division: F_DIV shares its divider
static int ula_code(int op, int *start, int *lat)
{
    int st = 0, la = 0, c = 0;
    switch (op) {
    case F_ADD: c = 3; break;   case F_SU1: c = 47; break;  case F_SU2: c = 48; break;
    case F_MLT: c = 5; break;   case F_SGN: c = 10; break;  case F_SCL: c = 49; break;
    case F_LES: c = 39; break;  case F_GRE: c = 41; break;  case F_NEG: c = 13; break;
    case F_ABS: c = 17; break;  case F_PST: c = 21; break;  case F_ROT: c = 46; break;
    case XPO:   c = 50; break;  case I2F:   c = 25; break;  case F2I:   c = 27; break;
    // ula.v: IDIV_STG 5; F_DIV 4, or 5 when it shares the integer divider
    case O_QUO:  c = 6; st = 0;  la = 4; break;
    case O_REM:  c = 8; st = 0;  la = 4; break;
    case O_FQUO: c = 7; st = 52; la = HAS_IDIV ? 4 : 3; break;
    }
    if (start) *start = st;
    if (lat) *lat = la;
    return c;
}

// the unit's parameter that builds an operation
static const char *ula_param(int op)
{
    switch (op) {
    case O_QUO: return "DIV"; case O_REM: return "MOD"; case O_FQUO: return "F_DIV";
    }
    return MNE[op];
}

// the constant an operation gives on constants (sapho_iss.c's binop and unop):
// a is the memory word or the stack's top, b the accumulator
static u64 fold2(int op, u64 a, u64 b)
{
    i64 x = sx(a), y = sx(b);
    switch (op) {
    case ADD: return wd((i128)x + y);
    case MLT: return wd((i128)x * y);
    case MLH: return wd(((i128)x * y) >> NU);
    case SGN: { u64 m = (y < 0) ? wd(-(i128)y) : b; return (x < 0) ? wd(-(i128)sx(m)) : m; }
    case AND: return a & b;
    case ORR: return a | b;
    case XOR: return a ^ b;
    case LAN: return (a != 0 && b != 0) ? 1 : 0;
    case LOR: return (a != 0 || b != 0) ? 1 : 0;
    case LES: return (x < y) ? 1 : 0;
    case GRE: return (x > y) ? 1 : 0;
    case EQU: return (a == b) ? 1 : 0;
    case SHL: return (b >= (u64)NU) ? 0 : wd((i128)(a << b));
    case SHR: return (b >= (u64)NU) ? 0 : (a & MASK) >> b;
    case SRS: return (b >= (u64)NU) ? wd(x < 0 ? -1 : 0) : wd(x >> b);
    }
    return 0;
}

static u64 fft_rev(u64 x)
{
    u64 lo = 0;
    int i;
    for (i = 0; i < FFTSIZ; i++) if ((x >> i) & 1) lo |= 1ull << (FFTSIZ - 1 - i);
    return (x & ~((1ull << FFTSIZ) - 1)) | lo;
}

static u64 fold1(int op, u64 x)
{
    switch (op) {
    case NEG: return wd(-(i128)sx(x));
    case ABS: return sx(x) < 0 ? wd(-(i128)sx(x)) : x;
    case PST: return sx(x) < 0 ? 0 : x;
    case NRM: return wd(sx(x) / NUGAIN);
    case INV: return wd(~(i64)x);
    case LIN: return (x == 0) ? 1 : 0;
    case O_FFTREV: return wd(fft_rev(x));
    }
    return 0;
}

// the delay of an operation, in adders of the word (a rough scale: --chain
// says how many fit in a cycle)
static double op_cost(int op)
{
    switch (op) {
    case MLT: case MLH: return 3.0;
    case AND: case ORR: case XOR: case INV: case O_FFTREV: return 0.2;
    case LAN: case LOR: case LIN: case EQU: case PST: return 0.5;
    case SGN: return 1.5;
    case F_ADD: case F_SU1: case F_SU2: case F_MLT: case I2F: return 4.5;
    case F2I: case F_SCL: case F_ROT: return 2.5;
    case F_LES: case F_GRE: return 2.0;
    case F_NEG: case F_ABS: case F_PST: case F_SGN: case XPO: return 1.0;
    case O_QUO: case O_REM: case O_FQUO: return 2.5;
    }
    return 1.0;
}

// ----------------------------------------------------------------------------
// the data memory: arrays, variables, constants ---------------------------------
// ----------------------------------------------------------------------------

typedef struct {
    int base, size;
    char *name;
    int written;        // some instruction writes a word of it
    int async;          // read with no register (a small memory)
    int used;           // some instruction of the circuit reads or writes it
} Arr;

static Arr *arrs;
static int narr;
static int *arr_of;      // by data address: its array, -1 for a scalar
static char *v_written;  // by data address: a scalar some instruction writes
static char *v_read;     // ... some instruction reads

static int ASYNC_MAX = 32;
static double CHAIN = 0;         // --chain; 0: 6, or 5 with #CKSTEP
static double unit_cost;         // with #CKSTEP, the slowest operation of the arithmetic unit (0: each its own)

static int *ptr_ins, n_ptr;     // the instructions that reach the memory through a pointer
static int *base_of;            // by instruction: the data address its constant offset is added to (-1: none)
static char *taken;             // by data address: the program takes its address (LEA)

static void read_map(const char *path)
{
    char *t = slurp(path, 0), *p;
    int i, cap = 0;
    arr_of = zalloc((size_t)MDATAS * sizeof *arr_of);
    for (i = 0; i < MDATAS; i++) arr_of[i] = -1;
    taken = zalloc((size_t)MDATAS + 1);
    base_of = zalloc(((size_t)MINSTS + 1) * sizeof *base_of);
    for (i = 0; i <= MINSTS; i++) base_of[i] = -1;
    if (!t) return;                      // no map: no array
    p = t;
    while (*p) {
        int base, size, n = 0;
        char name[1024];
        if (sscanf(p, "base %d %d", &base, &size) == 2) {
            if (base >= 0 && base < MINSTS && size >= 0 && size < MDATAS) base_of[base] = size;
        } else if (sscanf(p, "taken %d", &base) == 1) {
            if (base >= 0 && base < MDATAS) taken[base] = 1;
        } else if (sscanf(p, "pointer %d", &base) == 1) {
            ptr_ins = xgrow(ptr_ins, ((size_t)n_ptr + 1) * sizeof *ptr_ins);
            ptr_ins[n_ptr++] = base;
        } else if (sscanf(p, "array %d %d %1023s%n", &base, &size, name, &n) == 3 && base >= 0 && size > 0 && base + size <= MDATAS) {
            char *q;
            if (narr == cap) { cap = cap ? 2 * cap : 16; arrs = xgrow(arrs, (size_t)cap * sizeof *arrs); }
            memset(&arrs[narr], 0, sizeof arrs[narr]);
            arrs[narr].base = base; arrs[narr].size = size;
            arrs[narr].name = zalloc(strlen(name) + 8);
            // a Verilog identifier: what is not a letter, a digit or _ becomes _
            snprintf(arrs[narr].name, strlen(name) + 8, "a_%s", name);
            for (q = arrs[narr].name; *q; q++)
                if (!((*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') || *q == '_')) *q = '_';
            for (i = 0; i < size; i++) arr_of[base + i] = narr;
            narr++;
        }
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
    free(t);
    // A program with pointers: every word a pointer may reach -- a word whose
    // address is taken, and the whole array around it -- stays in one memory
    // with the processor's addresses, where a pointer is an index. The other
    // arrays and variables are what they are without pointers. ASSUMED, as
    // for an index: a pointer stays inside the object whose address was taken.
    if (n_ptr > 0) {
        int big = narr;
        if (narr == cap) { cap = cap ? 2 * cap : 16; arrs = xgrow(arrs, (size_t)cap * sizeof *arrs); }
        memset(&arrs[big], 0, sizeof arrs[big]);
        arrs[big].base = 0; arrs[big].size = MDATAS;
        arrs[big].name = zalloc(16); strcpy(arrs[big].name, "p_mem");
        narr++;
        for (i = 0; i < MDATAS; i++) {
            int a = arr_of[i], j;
            if (!taken[i]) continue;
            if (a < 0 || a == big) { arr_of[i] = big; continue; }
            for (j = arrs[a].base; j < arrs[a].base + arrs[a].size; j++) arr_of[j] = big;
        }
    }
    // two arrays whose names become the same identifier: the address tells them apart
    for (i = 0; i < narr; i++) {
        int j;
        for (j = 0; j < i; j++) if (strcmp(arrs[i].name, arrs[j].name) == 0) {
            char *nn = zalloc(strlen(arrs[i].name) + 16);
            sprintf(nn, "%s_%d", arrs[i].name, arrs[i].base);
            free(arrs[i].name); arrs[i].name = nn;
        }
    }
}

// ----------------------------------------------------------------------------
// the graph ----------------------------------------------------------------------
// ----------------------------------------------------------------------------

enum { K_CONST, K_VAR, K_ACCIN, K_STKIN, K_IN, K_CAD, K_BWORD, K_ARD, K_OP1, K_OP2 };

typedef struct {
    int k, op;
    int a, b;           // the operands (nodes; -1: none). K_ARD: a is the index
    u64 val;            // K_CONST: the word; K_VAR: the address; K_STKIN: words below the top; K_IN: the port; K_CAD: the link
    int arr, ver;       // K_ARD: the array, and how many writes of it came before
    int need;           // something the block leaves depends on it
    int step;           // the step its value is there
    int astep;          // K_ARD of a registered memory: the step its address is given
    double t;           // its delay inside the step
    int temp;           // read in a later step: it has a register
    int treg, last;     // which one (the registers are shared), and the last step that reads it
    int alias;          // a variable that gets this value (-1: none)
} Node;

enum { E_VARW, E_AWR, E_IN, E_OUT, E_TOM, E_CAD, E_BOT, E_BIN, E_TMB, E_CDB };

typedef struct {
    int k;
    int pos;            // the nodes there were when it happened: its place in the block
    int at;             // E_VARW: the address; E_AWR: the array; E_OUT: the port; E_TOM, E_CAD: the link
    int wstep;          // E_TOM, E_CAD: the step that waits for the partner; E_BOT, E_BIN: the step the burst runs in
    int arr, aux;       // E_BOT, E_BIN: the array (idx: its first word, val: how many); E_BIN: the node of the last word read
    int idx, val;       // nodes
    int step;
    int live;           // E_VARW: the last write of the variable in the block, and the variable is read
    int ins;            // the instruction
} Eff;

enum { T_FALL, T_JMP, T_COND, T_CALL, T_RET };

typedef struct {
    int first, last;    // instructions
    int n0, n1, e0, e1; // its nodes and effects
    int term, target, next, cond, condz;
    int accin, accout;  // nodes (-1: the accumulator is not read; accout == accin: not written)
    int npop;           // words taken from the stack as it was at the start
    int *push, npush;   // words left on it at the end (nodes), bottom first
    int reach, live_in, live_out;
    int nsteps, s0;     // its steps, and the state of the first
    int thread;         // an empty block: the block a jump to it really goes to
} Blk;

static Node *nodes; static int nnode, cnode;
static Eff  *effs;  static int neff, ceff;
static Blk  *blks;  static int nblk;
static int *blk_at;      // by instruction: the block that starts there (-1)

static int cur_blk;

static int new_node(int k, int op, int a, int b, u64 val, int arr, int ver)
{
    int i;
    Node *n;
    if (k != K_IN && k != K_CAD && k != K_BWORD)
        for (i = blks[cur_blk].n0; i < nnode; i++) {
            n = &nodes[i];
            if (n->k == k && n->op == op && n->a == a && n->b == b && n->val == val && n->arr == arr && n->ver == ver) return i;
        }
    if (nnode == cnode) { cnode = cnode ? 2 * cnode : 1024; nodes = xgrow(nodes, (size_t)cnode * sizeof *nodes); }
    n = &nodes[nnode];
    memset(n, 0, sizeof *n);
    n->k = k; n->op = op; n->a = a; n->b = b; n->val = val; n->arr = arr; n->ver = ver; n->alias = -1;
    return nnode++;
}

static int n_const(u64 w) { return new_node(K_CONST, 0, -1, -1, w & MASK, -1, 0); }

static int is_const(int n, u64 v) { return nodes[n].k == K_CONST && nodes[n].val == (v & MASK); }

// a is the memory word or the stack's top, b the accumulator
static int n_op2(int op, int a, int b)
{
    if (ula_code(op, NULL, NULL)) return new_node(K_OP2, op, a, b, 0, -1, 0);
    if (nodes[a].k == K_CONST && nodes[b].k == K_CONST) return n_const(fold2(op, nodes[a].val, nodes[b].val));
    switch (op) {
    case ADD: case ORR: case XOR:
        if (is_const(a, 0)) return b;
        if (is_const(b, 0)) return a;
        break;
    case MLT:
        if (is_const(a, 1)) return b;
        if (is_const(b, 1)) return a;
        if (is_const(a, 0) || is_const(b, 0)) return n_const(0);
        break;
    case AND:
        if (is_const(a, 0) || is_const(b, 0)) return n_const(0);
        break;
    case SHL: case SHR: case SRS:
        if (is_const(b, 0)) return a;
        break;
    }
    // a + b and b + a are one node
    if ((op == ADD || op == MLT || op == AND || op == ORR || op == XOR || op == EQU || op == LAN || op == LOR || op == MLH) && a > b) { int t = a; a = b; b = t; }
    return new_node(K_OP2, op, a, b, 0, -1, 0);
}

static int n_op1(int op, int x)
{
    if (ula_code(op, NULL, NULL)) return new_node(K_OP1, op, x, -1, 0, -1, 0);
    if (nodes[x].k == K_CONST) return n_const(fold1(op, nodes[x].val));
    if (op == NRM && NUGAIN == 1) return x;
    return new_node(K_OP1, op, x, -1, 0, -1, 0);
}

static void new_eff(int k, int at, int idx, int val, int ins)
{
    Eff *e;
    if (neff == ceff) { ceff = ceff ? 2 * ceff : 1024; effs = xgrow(effs, (size_t)ceff * sizeof *effs); }
    e = &effs[neff++];
    memset(e, 0, sizeof *e);
    e->k = k; e->at = at; e->idx = idx; e->val = val; e->pos = nnode; e->ins = ins;
}

// ----------------------------------------------------------------------------
// step 1: the blocks ---------------------------------------------------------------
// ----------------------------------------------------------------------------

static int i_op(int i) { return (int)(imem[i] >> NBOPER); }
static int i_x (int i) { return (int)(imem[i] & ((1u << NBOPER) - 1)); }

static void refuse(int i)
{
    char path[2048];
    snprintf(path, sizeof path, "%s/%s.v", prdir, prname);
    fatal(MSG_LEAN_ERR_UNSUPPORTED, MNE[i_op(i)], i, path);
}

static void make_blocks(void)
{
    char *lead = zalloc((size_t)MINSTS + 1);
    char *seen = zalloc((size_t)MINSTS + 1);
    int *work = zalloc(((size_t)MINSTS + 1) * sizeof *work), nw = 0, i, b;

    // the instructions the program reaches, and where a block starts
    lead[0] = 1; work[nw++] = 0;
    while (nw > 0) {
        i = work[--nw];
        while (i < MINSTS && !seen[i]) {
            int op = i_op(i), x = i_x(i);
            seen[i] = 1;
            if (op >= NOPCODES) fatal(MSG_LEAN_ERR_OPCODE, i, op);
            if (op == JMP || op == JIZ || op == JNZ || op == CAL) {
                if (x < MINSTS) { lead[x] = 1; work[nw++] = x; }
                if (i + 1 < MINSTS) lead[i + 1] = 1;
                if (op == JMP) break;
            }
            if (op == RET) { if (i + 1 < MINSTS) lead[i + 1] = 1; break; }
            i++;
        }
    }
    blk_at = zalloc((size_t)MINSTS * sizeof *blk_at);
    for (i = 0; i < MINSTS; i++) blk_at[i] = -1;
    for (i = 0; i < MINSTS; i++) if (seen[i] && (lead[i] || i == 0 || !seen[i - 1])) nblk++;
    blks = zalloc((size_t)nblk * sizeof *blks);
    b = -1;
    for (i = 0; i < MINSTS; i++) {
        if (!seen[i]) continue;
        if (lead[i] || i == 0 || !seen[i - 1]) { b++; blks[b].first = i; blk_at[i] = b; blks[b].reach = 1; }
        blks[b].last = i;
    }
    free(lead); free(seen); free(work);
}

// ----------------------------------------------------------------------------
// step 2: a block run symbolically ---------------------------------------------------
// ----------------------------------------------------------------------------

static int *cur_val;     // by data address: the node a scalar holds now (valid when cur_stamp is the block's)
static int *cur_stamp;
static int *arr_ver;     // by array: writes so far in the block
static int *arr_vstamp;
static int *arr_lastw;   // by array: the last write's effect in the block (-1)

static int acc_now, acc_in;
static int *sstk, nsstk, csstk, npop_in;

static int get_acc(void)
{
    if (acc_now < 0) {
        if (acc_in < 0) acc_in = new_node(K_ACCIN, 0, -1, -1, 0, -1, 0);
        acc_now = acc_in;
    }
    return acc_now;
}

static void s_push(int n)
{
    if (nsstk == csstk) { csstk = csstk ? 2 * csstk : 64; sstk = xgrow(sstk, (size_t)csstk * sizeof *sstk); }
    sstk[nsstk++] = n;
}

static int s_pop(void)
{
    if (nsstk > 0) return sstk[--nsstk];
    return new_node(K_STKIN, 0, -1, -1, (u64)npop_in++, -1, 0);
}

static int a_ver(int a)
{
    if (arr_vstamp[a] != cur_blk) { arr_vstamp[a] = cur_blk; arr_ver[a] = 0; arr_lastw[a] = -1; }
    return arr_ver[a];
}

// A delay line as a circular buffer (docs/design/lean-circuit.md). An array
// the program shifts whole by one word, x[k] = x[k-1] from the last word
// down to the second, is not moved: a base register moves instead, and every
// access to the array adds the base to its index. The loop that shifted it
// becomes one step. By array: the direction the base moves (0: the array is
// as the program has it); by block: the array that block shifted (-1: none),
// the loop's variable, the value the loop leaves in it and the block after.
static int *rot_dir, *rot_arr, *rot_k, *rot_exit;
static u64 *rot_final;
static int ROTATE = 1;                         // --no-rotate turns it off
static int n_rot;

// a variable that is not in the data memory: the base of array a
static int base_var(int a) { return MDATAS + a; }

static int scalar_rd(int x)
{
    if (cur_stamp[x] == cur_blk) return cur_val[x];
    if (!v_written[x]) return n_const(x < MDATAS ? dmem[x] : 0);
    return new_node(K_VAR, 0, -1, -1, (u64)x, -1, 0);
}

static void scalar_wr(int x, int n, int ins)
{
    cur_stamp[x] = cur_blk; cur_val[x] = n;
    new_eff(E_VARW, x, -1, n, ins);
}

// the word at index node idx of array a, as the block has left it
static int a_read(int a, int idx)
{
    int v = a_ver(a);
    if (rot_dir && rot_dir[a]) idx = n_op2(ADD, idx, scalar_rd(base_var(a)));
    // the word the block's last write put there
    if (arr_lastw[a] >= 0 && effs[arr_lastw[a]].idx == idx) return effs[arr_lastw[a]].val;
    arrs[a].used = 1;
    return new_node(K_ARD, 0, idx, -1, 0, a, v);
}

static void a_write(int a, int idx, int val, int ins)
{
    (void)a_ver(a);
    if (rot_dir && rot_dir[a]) idx = n_op2(ADD, idx, scalar_rd(base_var(a)));
    arrs[a].used = 1;
    new_eff(E_AWR, a, idx, val, ins);
    arr_lastw[a] = neff - 1;
    arr_ver[a]++;
}

// The array instruction i's operand x is in (-1: a scalar). The operand of
// an instruction with a constant offset may be past its array's last word
// (LDI_V x 3, the index going from -3 up), where the next array starts:
// data_map.txt says which array the instruction names
static int cur_ins;
static int arr_at(int x)
{
    if (cur_ins >= 0 && base_of[cur_ins] >= 0) return arr_of[base_of[cur_ins]];
    return (x < MDATAS) ? arr_of[x] : -1;
}

// the array an indirect instruction i with base x reaches (-1: none): with a
// number for a base (a pointer), the memory of the words a pointer reaches
static int arr_ind(int i, int x)
{
    int k;
    for (k = 0; k < n_ptr; k++) if (ptr_ins[k] == i) return narr - 1;
    cur_ins = i;
    return arr_at(x);
}

// the word at data address x
static int rd(int x)
{
    int a = arr_at(x);
    if (a >= 0) return a_read(a, n_const((u64)(x - arrs[a].base)));
    if (x >= MDATAS) return n_const(0);
    return scalar_rd(x);
}

static void wr(int x, int n, int ins)
{
    int a = arr_at(x);
    if (a >= 0) { a_write(a, n_const((u64)(x - arrs[a].base)), n, ins); return; }
    if (x >= MDATAS) return;
    scalar_wr(x, n, ins);
}

// the array an indirect instruction with base x reaches, and its index node
// from the index the program computed
static int ind(int i, int x, int idx, int *arr)
{
    int a = arr_ind(i, x), off;
    if (a < 0) fatal(MSG_LEAN_ERR_POINTER, i, MNE[i_op(i)], x);
    off = x - arrs[a].base;
    *arr = a;
    return (off == 0) ? idx : n_op2(ADD, n_const((u64)off), idx);
}

static void run_block(int b)
{
    Blk *B = &blks[b];
    int i, a, base, n, arr;
    int dv_a = -1, dv_b = -1, dv_k = 0;      // the division started and not read yet

    cur_blk = b;
    B->n0 = nnode; B->e0 = neff;
    acc_now = -1; acc_in = -1; nsstk = 0; npop_in = 0;
    B->term = T_FALL; B->target = -1; B->cond = -1;
    B->next = (B->last + 1 < MINSTS) ? blk_at[B->last + 1] : -1;

    // the loop that shifted an array: the base moves, the loop's variable
    // gets the value the loop left in it, and the block after comes next
    if (rot_arr && rot_arr[b] >= 0) {
        int bv = base_var(rot_arr[b]);
        cur_ins = -1;
        scalar_wr(bv, n_op2(ADD, scalar_rd(bv), n_const(rot_dir[rot_arr[b]] < 0 ? MASK : 1)), B->first);
        scalar_wr(rot_k[b], n_const(rot_final[b]), B->first);
        B->term = T_JMP; B->target = rot_exit[b];
        B->accin = -1; B->accout = -2; B->npop = 0; B->npush = 0;
        B->push = zalloc(sizeof *B->push);
        B->n1 = nnode; B->e1 = neff;
        return;
    }

    for (i = B->first; i <= B->last; i++) {
        int op = i_op(i), x = i_x(i);
        cur_ins = i;
        switch (op) {
        case NOP: break;
        case LOD: acc_now = rd(x); break;
        case P_LOD: s_push(get_acc()); acc_now = rd(x); break;
        case LDI: n = ind(i, x, get_acc(), &arr); acc_now = a_read(arr, n); break;
        case ILI: n = ind(i, x, n_op1(O_FFTREV, get_acc()), &arr); acc_now = a_read(arr, n); break;
        case SET: wr(x, get_acc(), i); break;
        case SET_P: wr(x, get_acc(), i); acc_now = s_pop(); break;
        case STI: a = s_pop(); n = ind(i, x, a, &arr); a_write(arr, n, get_acc(), i); break;
        case ISI: a = s_pop(); n = ind(i, x, n_op1(O_FFTREV, a), &arr); a_write(arr, n, get_acc(), i); break;
        case PSH: s_push(get_acc()); break;
        case POP: acc_now = s_pop(); break;
        case INN: case P_INN: case F_INN: case PF_INN:
            if (op == P_INN || op == PF_INN) s_push(get_acc());
            acc_now = new_node(K_IN, 0, -1, -1, (u64)x, -1, 0);
            new_eff(E_IN, x, -1, acc_now, i);
            if (op == F_INN || op == PF_INN) acc_now = n_op1(I2F, acc_now);
            break;
        // a division starts here and is read by QUO, REM or F_QUO, a few
        // words on in the same block (the compilers' sequence, #113)
        case DIV: case MOD:     dv_a = rd(x);    dv_b = get_acc(); dv_k = 1; break;
        case S_DIV: case S_MOD: dv_a = s_pop();  dv_b = get_acc(); dv_k = 1; break;
        case F_DIV:             dv_a = rd(x);    dv_b = get_acc(); dv_k = 2; break;
        case SF_DIV:            dv_a = s_pop();  dv_b = get_acc(); dv_k = 2; break;
        case QUO: case REM: case F_QUO:
            if (dv_k != ((op == F_QUO) ? 2 : 1)) refuse(i);
            acc_now = n_op2(op == QUO ? O_QUO : op == REM ? O_REM : O_FQUO, dv_a, dv_b);
            dv_k = 0;
            break;
        case OUT: new_eff(E_OUT, x, -1, get_acc(), i); break;
        // the links (docs/design/toma-and-cade-links.md): TOM k offers the
        // accumulator and waits until the partner takes it, CAD k waits for
        // a word and takes it
        // the bursts (docs/design/burst.md): N words of an array to or from
        // a port, a word a clock; N comes off the stack and the accumulator
        // has the array's address, which has to be one the program wrote
        case BOT: case BIN: case TMB: case CDB: {
            int cnt = s_pop(), ptr = get_acc(), ad;
            int wr = (op == BIN || op == CDB);
            if (nodes[ptr].k != K_CONST || nodes[ptr].val >= (u64)MDATAS || arr_of[ad = (int)nodes[ptr].val] < 0) refuse(i);
            if (op == TMB && (x >= 64 || !BIT(TOMS, x) || !PIN_TMB)) refuse(i);
            if (op == CDB && (x >= 64 || !BIT(CADS, x) || !PIN_CDB)) refuse(i);
            arr = arr_of[ad];
            (void)a_ver(arr);
            arrs[arr].used = 1;
            new_eff(op == BOT ? E_BOT : op == BIN ? E_BIN : op == TMB ? E_TMB : E_CDB, x, n_const((u64)(ad - arrs[arr].base)), cnt, i);
            effs[neff - 1].arr = arr;
            if (wr) {
                // the accumulator ends with the last word read (the address, if there was none)
                acc_now = new_node(K_BWORD, 0, -1, -1, (u64)ad, -1, 0);
                effs[neff - 1].aux = acc_now;
                arrs[arr].written = 1;
                arr_ver[arr]++; arr_lastw[arr] = -1;
            }
            break;
        }
        case TOM:
            if (x >= 64 || !BIT(TOMS, x)) refuse(i);
            new_eff(E_TOM, x, -1, get_acc(), i);
            break;
        case CAD:
            if (x >= 64 || !BIT(CADS, x)) refuse(i);
            acc_now = new_node(K_CAD, 0, -1, -1, (u64)x, -1, 0);
            new_eff(E_CAD, x, -1, acc_now, i);
            break;
        case JMP: B->term = T_JMP; B->target = blk_at[x]; break;
        case JIZ: case JNZ: B->term = T_COND; B->target = blk_at[x]; B->cond = get_acc(); B->condz = (op == JIZ); break;
        case CAL: B->term = T_CALL; B->target = blk_at[x]; break;
        case RET: B->term = T_RET; break;
        case INC: case P_INC:
            if (op == P_INC) s_push(get_acc());
            acc_now = n_op2(ADD, rd(x), n_const(1));
            wr(x, acc_now, i);
            break;
        default:
            switch (op_form(op, &base)) {
            case F_BIN_M: n = rd(x); acc_now = n_op2(base, n, get_acc()); break;
            case F_BIN_S: a = s_pop(); acc_now = n_op2(base, a, get_acc()); break;
            case F_UN_A:  acc_now = n_op1(base, get_acc()); break;
            case F_UN_M:  acc_now = n_op1(base, rd(x)); break;
            case F_UN_PM: s_push(get_acc()); acc_now = n_op1(base, rd(x)); break;
            default: refuse(i);
            }
        }
    }
    if (dv_k) refuse(B->last);                          // a division read in another block
    if (B->term == T_FALL && B->next < 0) { B->term = T_JMP; B->target = b; }   // past the end: stay
    if (B->term != T_FALL && B->term != T_RET && B->target < 0) B->target = b;   // a jump to no instruction
    if ((B->term == T_COND || B->term == T_CALL) && B->next < 0) B->next = b;
    B->accin = acc_in;
    B->accout = (acc_now < 0) ? acc_in : acc_now;
    if (acc_now < 0) B->accout = -2;                    // the block never touched the accumulator
    B->npop = npop_in;
    B->npush = nsstk;
    B->push = zalloc((size_t)nsstk * sizeof *B->push);
    memcpy(B->push, sstk, (size_t)nsstk * sizeof *B->push);
    B->n1 = nnode; B->e1 = neff;
}

// which scalars the reachable program writes and reads
static void scan_data(void)
{
    int b, i, base;
    v_written = zalloc((size_t)MDATAS + (size_t)narr + 2);     // the data words, then a base per array (base_var)
    v_read    = zalloc((size_t)MDATAS + (size_t)narr + 2);
    for (b = 0; b < nblk; b++)
        for (i = blks[b].first; i <= blks[b].last; i++) {
            int op = i_op(i), x = i_x(i), f, a;
            if (op == STI || op == ISI) {
                a = arr_ind(i, x);
                if (a >= 0) arrs[a].written = 1;
                continue;
            }
            cur_ins = i;
            a = arr_at(x);
            if (a < 0 && x >= MDATAS) continue;
            switch (op) {
            case SET: case SET_P:
                if (a >= 0) arrs[a].written = 1; else v_written[x] = 1;
                break;
            case DIV: case MOD: case S_DIV: case S_MOD:
                HAS_IDIV = 1;
                if ((op == DIV || op == MOD) && a < 0) v_read[x] = 1;
                break;
            case F_DIV:
                if (a < 0) v_read[x] = 1;
                break;
            case INC: case P_INC:
                if (a >= 0) arrs[a].written = 1; else { v_written[x] = 1; v_read[x] = 1; }
                break;
            case LOD: case P_LOD:
                if (a < 0) v_read[x] = 1;
                break;
            default:
                f = op_form(op, &base);
                if ((f == F_BIN_M || f == F_UN_M || f == F_UN_PM) && a < 0) v_read[x] = 1;
            }
        }
}

// ----------------------------------------------------------------------------
// the accumulator across blocks, what a block needs, empty blocks -----------------
// ----------------------------------------------------------------------------

static int has_acc, has_stk, has_ret;

static int thread_of(int b)
{
    int guard = 0;
    while (blks[b].thread >= 0 && blks[b].thread != b && guard++ < nblk) b = blks[b].thread;
    return b;
}

static void need(int n)
{
    while (n >= 0 && !nodes[n].need) {
        nodes[n].need = 1;
        if (nodes[n].b >= 0) need(nodes[n].b);
        n = nodes[n].a;
    }
}

static void analyse(void)
{
    int b, e, i, changed = 1;

    has_acc = has_stk = has_ret = 0;

    // the accumulator is live at a block's start when the block reads it
    // before writing it, or passes it on to one that does
    for (b = 0; b < nblk; b++) blks[b].live_in = blks[b].accin >= 0;
    while (changed) {
        changed = 0;
        for (b = nblk - 1; b >= 0; b--) {
            Blk *B = &blks[b];
            int out = 0, in;
            switch (B->term) {
            case T_FALL: out = B->next >= 0 && blks[B->next].live_in; break;
            case T_JMP:  out = blks[B->target].live_in; break;
            case T_COND: out = blks[B->target].live_in || (B->next >= 0 && blks[B->next].live_in); break;
            case T_CALL: out = blks[B->target].live_in; break;
            case T_RET:  // any block after a call
                for (i = 0; i < nblk; i++)
                    if (blks[i].term == T_CALL && blks[i].next >= 0 && blks[blks[i].next].live_in) out = 1;
                break;
            }
            in = B->accin >= 0 || (out && B->accout == -2);
            if (out != B->live_out || in != B->live_in) { B->live_out = out; B->live_in = in; changed = 1; }
        }
    }
    for (b = 0; b < nblk; b++) {
        if (blks[b].live_in) has_acc = 1;
        if (blks[b].npop || blks[b].npush) has_stk = 1;
        if (blks[b].term == T_CALL || blks[b].term == T_RET) has_ret = 1;
    }

    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        int any = 0;
        for (e = B->e0; e < B->e1; e++) {
            Eff *E = &effs[e];
            if (E->k == E_VARW) {
                // the block's last write of a variable something reads
                int later = 0, f;
                for (f = e + 1; f < B->e1; f++) if (effs[f].k == E_VARW && effs[f].at == E->at) later = 1;
                E->live = !later && v_read[E->at] && !(nodes[E->val].k == K_VAR && (int)nodes[E->val].val == E->at);
                if (E->live) { need(E->val); any = 1; }
            } else {
                if (E->idx >= 0) need(E->idx);
                need(E->val);
                any = 1;
            }
        }
        if (B->cond >= 0) need(B->cond);
        if (B->live_out && B->accout >= 0) need(B->accout);
        for (i = 0; i < B->npush; i++) need(B->push[i]);
        // a block that only goes somewhere else: the jumps to it go there
        B->thread = -1;
        if (B->e1 > B->e0 && !any) for (e = B->e0; e < B->e1; e++) if (effs[e].k != E_VARW) any = 1;
        if (!any && B->npop == 0 && B->npush == 0 && (B->accout == -2 || B->accout == B->accin || !B->live_out)) {
            if (B->term == T_JMP && B->target != b) B->thread = B->target;
            if (B->term == T_FALL && B->next >= 0)  B->thread = B->next;
        }
    }
    // block 0 keeps its state: the reset goes there
    blks[0].thread = -1;
    // what nothing reaches any more
    for (b = 0; b < nblk; b++) blks[b].reach = 0;
    {
        int *work = zalloc((size_t)nblk * sizeof *work), nw = 0;
        blks[0].reach = 1; work[nw++] = 0;
        while (nw > 0) {
            Blk *B = &blks[work[--nw]];
            int t[2], k;
            t[0] = (B->term == T_FALL) ? B->next : (B->term == T_RET) ? -1 : B->target;
            t[1] = (B->term == T_COND || B->term == T_CALL) ? B->next : -1;
            for (k = 0; k < 2; k++) if (t[k] >= 0) {
                int d = thread_of(t[k]);
                if (!blks[d].reach) { blks[d].reach = 1; work[nw++] = d; }
            }
        }
        free(work);
    }
}

// ----------------------------------------------------------------------------
// the delay line as a circular buffer ----------------------------------------------
// ----------------------------------------------------------------------------

// the value of node n when variable k holds kv; 0 when it depends on anything else
static int ev(int n, int k, u64 kv, u64 *out)
{
    Node *N = &nodes[n];
    u64 a, b;
    switch (N->k) {
    case K_CONST: *out = N->val; return 1;
    case K_VAR:   if ((int)N->val != k) return 0; *out = kv; return 1;
    case K_OP1:
        if (ula_code(N->op, NULL, NULL) || !ev(N->a, k, kv, &a)) return 0;
        *out = fold1(N->op, a); return 1;
    case K_OP2:
        if (ula_code(N->op, NULL, NULL) || !ev(N->a, k, kv, &a) || !ev(N->b, k, kv, &b)) return 0;
        *out = fold2(N->op, a, b); return 1;
    }
    return 0;
}

// The value variable k has when block L starts, if it is one constant
// whichever way the program gets there (L's own jump back to itself aside):
// each block passes on the constant it leaves in k, or the one it found.
static int const_at(int L, int k, u64 *out)
{
    enum { TOP, CONST, BOTTOM };
    int *is = zalloc((size_t)nblk * sizeof *is), *os = zalloc((size_t)nblk * sizeof *os);
    u64 *iv = zalloc((size_t)nblk * sizeof *iv), *ov = zalloc((size_t)nblk * sizeof *ov);
    int b, e, j, changed = 1, rounds = 0, ok;
    while (changed && rounds++ < 3 * nblk + 8) {
        changed = 0;
        for (b = 0; b < nblk; b++) is[b] = TOP;
        is[0] = CONST; iv[0] = (k < MDATAS) ? dmem[k] : 0;          // the reset: what the memory starts with
        for (b = 0; b < nblk; b++) {
            Blk *B = &blks[b];
            int t[2], nt = 0, all_ret = 0;
            if (os[b] == TOP) continue;
            switch (B->term) {
            case T_FALL: t[nt++] = B->next; break;
            case T_JMP:  t[nt++] = B->target; break;
            case T_COND: t[nt++] = B->target; t[nt++] = B->next; break;
            case T_CALL: t[nt++] = B->target; break;
            case T_RET:  all_ret = 1; break;
            }
            for (j = 0; j < nblk; j++) {
                int to = 0, q;
                if (all_ret) to = j > 0 && blks[j - 1].term == T_CALL && blks[j - 1].next == j;
                for (q = 0; q < nt; q++) if (t[q] == j) to = 1;
                if (!to || (b == L && j == L)) continue;
                if (is[j] == TOP) { is[j] = os[b]; iv[j] = ov[b]; }
                else if (is[j] == CONST && (os[b] != CONST || ov[b] != iv[j])) is[j] = BOTTOM;
            }
        }
        for (b = 0; b < nblk; b++) {
            int ns = is[b];
            u64 nv = iv[b];
            for (e = blks[b].e0; e < blks[b].e1; e++)
                if (effs[e].k == E_VARW && effs[e].at == k) {
                    if (nodes[effs[e].val].k == K_CONST) { ns = CONST; nv = nodes[effs[e].val].val; }
                    else ns = BOTTOM;
                }
            if (ns != os[b] || (ns == CONST && nv != ov[b])) { os[b] = ns; ov[b] = nv; changed = 1; }
        }
    }
    ok = !changed && is[L] == CONST;
    if (ok) *out = iv[L];
    free(is); free(os); free(iv); free(ov);
    return ok;
}

// Finds the loops that shift an array whole by one word. Such a loop is one
// block that jumps back to itself and does nothing but x[i] = x[j] and the
// update of its variable; it is RUN here, from the constant its variable
// starts with, and has to do exactly x[n-1] = x[n-2], ..., x[1] = x[0] (or
// x[0] = x[1], ..., x[n-2] = x[n-1]) and leave. The word the shift does not
// fill (x[0], or x[n-1]) holds the old first word in the program and the old
// last one in the circular buffer: the block after the loop has to write it
// before reading the array. Anything else and the array stays as it is.
static void find_rot(void)
{
    int b, e, i;
    rot_dir = zalloc(((size_t)narr + 1) * sizeof *rot_dir);
    rot_arr = zalloc((size_t)nblk * sizeof *rot_arr);
    rot_k = zalloc((size_t)nblk * sizeof *rot_k);
    rot_exit = zalloc((size_t)nblk * sizeof *rot_exit);
    rot_final = zalloc((size_t)nblk * sizeof *rot_final);
    for (b = 0; b < nblk; b++) rot_arr[b] = -1;
    if (!ROTATE) return;
    for (b = 0; b < nblk; b++) {
        Blk *L = &blks[b], *X;
        int ex, aw = -1, kaddr = -1, kw = -1, x, n, sgn = 0, pairs = 0, ok = 1, left = 0, first = -1;
        u64 kv, di, si, nk, cv;
        if (!L->reach || L->term != T_COND) continue;
        if (L->target == b && L->next != b) ex = L->next;
        else if (L->next == b && L->target != b) ex = L->target;
        else continue;
        if (ex < 0 || L->npop || L->npush || L->accin >= 0 || blks[ex].live_in) continue;
        for (e = L->e0; e < L->e1; e++) {
            Eff *E = &effs[e];
            if (E->k == E_AWR) { if (aw >= 0) ok = 0; aw = e; }
            else if (E->k == E_VARW) { if (kaddr >= 0 && kaddr != E->at) ok = 0; kaddr = E->at; kw = e; }
            else ok = 0;
        }
        if (!ok || aw < 0 || kaddr < 0) continue;
        x = effs[aw].at;
        n = arrs[x].size;
        if (rot_dir[x] || (n_ptr > 0 && x == narr - 1) || n < 2 || (n & (n - 1))) continue;
        if (nodes[effs[aw].val].k != K_ARD || nodes[effs[aw].val].arr != x || nodes[effs[aw].val].ver != 0) continue;
        for (e = 0; e < neff; e++) if (effs[e].k >= E_BOT && effs[e].arr == x) ok = 0;    // a burst walks the array itself
        if (!ok || !const_at(b, kaddr, &kv)) continue;
        for (i = 0; i < n + 2 && ok && !left; i++) {
            int stay;
            if (!ev(effs[aw].idx, kaddr, kv, &di) || !ev(nodes[effs[aw].val].a, kaddr, kv, &si) ||
                !ev(effs[kw].val, kaddr, kv, &nk) || !ev(L->cond, kaddr, kv, &cv)) { ok = 0; break; }
            if (i == 0) sgn = (di == (u64)n - 1 && si == di - 1) ? -1 : (di == 0 && si == 1) ? 1 : 0;
            if (!sgn || (sgn < 0 && (di != (u64)(n - 1 - i) || si != di - 1)) || (sgn > 0 && (di != (u64)i || si != di + 1))) { ok = 0; break; }
            pairs++;
            stay = (((cv == 0) ? 1 : 0) == L->condz) ? (L->target == b) : (L->next == b);
            kv = nk;
            if (!stay) left = 1;
        }
        if (!ok || !left || pairs != n - 1) continue;
        X = &blks[ex];
        for (e = X->e0; e < X->e1; e++) if (effs[e].k == E_AWR && effs[e].at == x) { first = e; break; }
        if (first < 0 || nodes[effs[first].idx].k != K_CONST || nodes[effs[first].idx].val != (u64)(sgn < 0 ? 0 : n - 1)) continue;
        for (i = X->n0; i < X->n1; i++) if (nodes[i].need && nodes[i].k == K_ARD && nodes[i].arr == x && nodes[i].ver == 0) ok = 0;
        if (!ok) continue;
        rot_dir[x] = sgn; rot_arr[b] = x; rot_k[b] = kaddr; rot_final[b] = kv; rot_exit[b] = ex;
        n_rot++;
    }
}

// ----------------------------------------------------------------------------
// the bits a variable needs ---------------------------------------------------------
// ----------------------------------------------------------------------------
// A variable that only ever holds 0 to 255 gets a register of 8 bits, read
// with zeros above: the adders and comparators it feeds lose the bits that
// are always 0 in synthesis. The range of each variable is worked out by
// running the blocks on intervals until nothing changes: a block's operations
// give the interval of each value, a jump on a comparison with a known
// interval narrows the variable on each way out (k < 256 on the way that
// stays in the loop), and a variable that keeps growing after many rounds is
// given the whole word. Only a range that starts at 0 or above narrows the
// register: a negative value would need its sign copied into every bit above.

typedef struct { i64 lo, hi; } Iv;      // lo > hi: no value yet
static int *v_bits;                     // by variable: the bits of its register (0: the whole word)
static int NARROW = 1;                  // --no-narrow turns it off
static i64 IMIN, IMAX;

static Iv iv_full(void) { Iv r; r.lo = IMIN; r.hi = IMAX; return r; }
static Iv iv_c(i64 v)   { Iv r; r.lo = v; r.hi = v; return r; }
static int iv_none(Iv a) { return a.lo > a.hi; }
static Iv iv_fit(i128 lo, i128 hi) { Iv r; if (lo < IMIN || hi > IMAX) return iv_full(); r.lo = (i64)lo; r.hi = (i64)hi; return r; }
static Iv iv_join(Iv a, Iv b)
{
    if (iv_none(a)) return b;
    if (iv_none(b)) return a;
    if (b.lo < a.lo) a.lo = b.lo;
    if (b.hi > a.hi) a.hi = b.hi;
    return a;
}
static int iv_bits(i64 v) { int b = 0; while (v > 0) { b++; v >>= 1; } return b; }

// a is the memory word or the stack's top, b the accumulator, as in fold2
static Iv iv_op2(int op, Iv a, Iv b)
{
    i128 c[4], lo, hi;
    int i;
    if (iv_none(a) || iv_none(b) || ula_code(op, NULL, NULL)) return iv_full();
    switch (op) {
    case ADD: return iv_fit((i128)a.lo + b.lo, (i128)a.hi + b.hi);
    case MLT:
        c[0] = (i128)a.lo * b.lo; c[1] = (i128)a.lo * b.hi; c[2] = (i128)a.hi * b.lo; c[3] = (i128)a.hi * b.hi;
        lo = hi = c[0];
        for (i = 1; i < 4; i++) { if (c[i] < lo) lo = c[i]; if (c[i] > hi) hi = c[i]; }
        return iv_fit(lo, hi);
    case AND:
        if (a.lo >= 0 && b.lo >= 0) return iv_fit(0, a.hi < b.hi ? a.hi : b.hi);
        if (a.lo >= 0) return iv_fit(0, a.hi);
        if (b.lo >= 0) return iv_fit(0, b.hi);
        break;
    case ORR: case XOR:
        if (a.lo >= 0 && b.lo >= 0) return iv_fit(0, ((i128)1 << iv_bits(a.hi > b.hi ? a.hi : b.hi)) - 1);
        break;
    case LES: case GRE: case EQU: case LAN: case LOR: return iv_fit(0, 1);
    case SHR: case SRS:                 // in1 shifted right by the accumulator
        if (a.lo >= 0) return iv_fit(0, a.hi);
        break;
    case SHL:
        if (a.lo >= 0 && b.lo == b.hi && b.lo >= 0 && b.lo < NU) return iv_fit((i128)a.lo << b.lo, (i128)a.hi << b.lo);
        break;
    }
    return iv_full();
}

static Iv iv_op1(int op, Iv a)
{
    if (iv_none(a) || ula_code(op, NULL, NULL)) return iv_full();
    switch (op) {
    case NEG: return iv_fit(-(i128)a.hi, -(i128)a.lo);
    case ABS: if (a.lo >= 0) return a; return iv_fit(0, (-(i128)a.lo > a.hi) ? -(i128)a.lo : a.hi);
    case PST: if (a.hi < 0) return iv_c(0); return iv_fit(a.lo > 0 ? a.lo : 0, a.hi);
    case INV: return iv_fit(-(i128)a.hi - 1, -(i128)a.lo - 1);
    case LIN: return iv_fit(0, 1);
    }
    return iv_full();
}

static int *vd, nvd;                    // by variable: its place among the registers (-1: not one)
static Iv *niv;                         // by node, in the block being run

// the register whose value, when the block ends, is node n's (-1: none)
static int reg_of_node(int b, int n)
{
    Blk *B = &blks[b];
    int e, x;
    for (e = B->e0; e < B->e1; e++) if (effs[e].k == E_VARW && effs[e].live && effs[e].val == n) return vd[effs[e].at];
    if (nodes[n].k != K_VAR) return -1;
    x = (int)nodes[n].val;
    for (e = B->e0; e < B->e1; e++) if (effs[e].k == E_VARW && effs[e].live && effs[e].at == x) return -1;
    return vd[x];
}

// On the way out where node c is nonzero (nz) or zero: what that says of
// the registers. Returns 0 when that way cannot be taken.
static int refine(int b, Iv *st, int c, int nz)
{
    for (;;) {
        Node *N = &nodes[c];
        if (N->k == K_OP1 && N->op == LIN) { c = N->a; nz = !nz; continue; }
        if (N->k == K_OP2 && N->op == EQU && is_const(N->a, 0)) { c = N->b; nz = !nz; continue; }
        if (N->k == K_OP2 && N->op == EQU && is_const(N->b, 0)) { c = N->a; nz = !nz; continue; }
        break;
    }
    {
        Node *N = &nodes[c];
        int r;
        if (N->k == K_OP2 && (N->op == LES || N->op == GRE)) {
            // LES: in1 < acc; GRE: in1 > acc. lt: the pair (x, y) with x < y on this way, or x >= y
            int x = (N->op == LES) ? N->a : N->b, y = (N->op == LES) ? N->b : N->a;
            Iv ix = niv[x], iy = niv[y];
            if ((r = reg_of_node(b, x)) >= 0) {
                if (nz) { if (iy.hi == IMIN) return 0; if (iy.hi - 1 < st[r].hi) st[r].hi = iy.hi - 1; }      // x < y
                else    { if (iy.lo > st[r].lo) st[r].lo = iy.lo; }              // x >= y
                if (iv_none(st[r])) return 0;
            }
            if ((r = reg_of_node(b, y)) >= 0) {
                if (nz) { if (ix.lo == IMAX) return 0; if (ix.lo + 1 > st[r].lo) st[r].lo = ix.lo + 1; }      // y > x
                else    { if (ix.hi < st[r].hi) st[r].hi = ix.hi; }              // y <= x
                if (iv_none(st[r])) return 0;
            }
        } else if (N->k == K_OP2 && N->op == EQU) {
            if (nz) {
                if ((r = reg_of_node(b, N->a)) >= 0) { if (niv[N->b].lo > st[r].lo) st[r].lo = niv[N->b].lo; if (niv[N->b].hi < st[r].hi) st[r].hi = niv[N->b].hi; if (iv_none(st[r])) return 0; }
                if ((r = reg_of_node(b, N->b)) >= 0) { if (niv[N->a].lo > st[r].lo) st[r].lo = niv[N->a].lo; if (niv[N->a].hi < st[r].hi) st[r].hi = niv[N->a].hi; if (iv_none(st[r])) return 0; }
            }
        } else if ((r = reg_of_node(b, c)) >= 0) {
            if (!nz) { if (st[r].lo > 0 || st[r].hi < 0) return 0; st[r] = iv_c(0); }
            else if (st[r].lo == 0) { st[r].lo = 1; if (iv_none(st[r])) return 0; }
        }
    }
    return 1;
}

static void find_bits(void)
{
    const int LIMIT = 8192;             // changes of one variable at one block before it gets the whole word
    Iv *in, *out, *aiv, *g;
    int *cnt, *acnt;
    char *dirty, *seen;                 // by block: to run again; reached at all (its registers have ranges)
    int b, e, n, i, x, changed = 1, round = 0;

    v_bits = zalloc(((size_t)MDATAS + (size_t)narr + 2) * sizeof *v_bits);
    if (!NARROW) return;
    IMIN = (i64)(~0ull << (NU - 1)); IMAX = ~IMIN;
    vd = zalloc(((size_t)MDATAS + (size_t)narr + 2) * sizeof *vd);
    for (x = 0; x < MDATAS + narr + 2; x++) {
        int reg = (x < MDATAS) ? (arr_of[x] < 0 && v_written[x] && v_read[x]) : (x - MDATAS < narr && rot_dir[x - MDATAS]);
        vd[x] = reg ? nvd++ : -1;
    }
    if (nvd == 0) return;
    in = zalloc((size_t)nblk * (size_t)nvd * sizeof *in);
    cnt = zalloc((size_t)nblk * (size_t)nvd * sizeof *cnt);
    out = zalloc((size_t)nvd * sizeof *out);
    g = zalloc((size_t)nvd * sizeof *g);
    aiv = zalloc(((size_t)narr + 1) * sizeof *aiv);
    acnt = zalloc(((size_t)narr + 1) * sizeof *acnt);
    niv = zalloc(((size_t)nnode + 1) * sizeof *niv);
    dirty = zalloc((size_t)nblk + 1);
    seen = zalloc((size_t)nblk + 1);
    for (i = 0; i < nblk * nvd; i++) { in[i].lo = 1; in[i].hi = 0; }
    for (i = 0; i < nvd; i++) { g[i].lo = 1; g[i].hi = 0; }
    // the reset finds the memory's contents; an array has had every word it starts with
    for (x = 0; x < MDATAS + narr + 2; x++) if (vd[x] >= 0) in[vd[x]] = iv_c(x < MDATAS ? sx(dmem[x]) : 0);
    for (i = 0; i < narr; i++) {
        int k;
        aiv[i].lo = 1; aiv[i].hi = 0;
        for (k = 0; k < arrs[i].size && arrs[i].base + k < MDATAS; k++) aiv[i] = iv_join(aiv[i], iv_c(sx(dmem[arrs[i].base + k])));
        if (n_ptr > 0 && i == narr - 1) aiv[i] = iv_full();         // what a pointer reaches
    }
    dirty[0] = 1; seen[0] = 1;
    while (changed) {
        changed = 0;
        if (++round > 4 * LIMIT) { free(in); free(cnt); free(out); free(g); free(aiv); free(acnt); free(niv); free(dirty); free(seen); return; }   // give up: every register whole
        for (b = 0; b < nblk; b++) {
            Blk *B = &blks[b];
            Iv *I = in + (size_t)b * nvd;
            int t[2], tz[2], nt = 0, k;
            if (!B->reach || !dirty[b] || !seen[b]) continue;
            dirty[b] = 0;
            for (n = B->n0; n < B->n1; n++) {
                Node *N = &nodes[n];
                switch (N->k) {
                case K_CONST: niv[n] = iv_c(sx(N->val)); break;
                case K_VAR:   niv[n] = (vd[N->val] >= 0) ? I[vd[N->val]] : iv_full(); if (iv_none(niv[n])) niv[n] = iv_full(); break;
                case K_ARD:   niv[n] = iv_none(aiv[N->arr]) ? iv_full() : aiv[N->arr]; break;
                case K_OP1:   niv[n] = iv_op1(N->op, niv[N->a]); break;
                case K_OP2:   niv[n] = iv_op2(N->op, niv[N->a], niv[N->b]); break;
                default:      niv[n] = iv_full();
                }
            }
            memcpy(out, I, (size_t)nvd * sizeof *out);
            for (e = B->e0; e < B->e1; e++) {
                Eff *E = &effs[e];
                Iv w;
                if (E->k == E_VARW && E->live && vd[E->at] >= 0) {
                    out[vd[E->at]] = niv[E->val];
                    g[vd[E->at]] = iv_join(g[vd[E->at]], niv[E->val]);
                } else if (E->k == E_AWR || E->k == E_BIN || E->k == E_CDB) {
                    int a = (E->k == E_AWR) ? E->at : E->arr;
                    w = (E->k == E_AWR) ? iv_join(aiv[a], niv[E->val]) : iv_full();
                    if (w.lo != aiv[a].lo || w.hi != aiv[a].hi) {
                        if (++acnt[a] > LIMIT) w = iv_full();
                        aiv[a] = w; changed = 1;
                        for (k = 0; k < nblk; k++) dirty[k] = 1;       // every reader runs again
                    }
                }
            }
            switch (B->term) {
            case T_FALL: t[nt] = B->next; tz[nt++] = -1; break;
            case T_JMP:  t[nt] = B->target; tz[nt++] = -1; break;
            case T_COND: t[nt] = B->target; tz[nt++] = !B->condz; t[nt] = B->next; tz[nt++] = B->condz; break;
            case T_CALL: t[nt] = B->target; tz[nt++] = -1; break;
            }
            for (k = 0; k < (B->term == T_RET ? nblk : nt); k++) {
                int to, v;
                Iv *S, *st;
                if (B->term == T_RET) { if (!(blks[k].reach && blks[k].term == T_CALL && blks[k].next >= 0)) continue; to = thread_of(blks[k].next); }
                else { if (t[k] < 0) continue; to = thread_of(t[k]); }
                st = zalloc((size_t)nvd * sizeof *st);
                memcpy(st, out, (size_t)nvd * sizeof *st);
                if (B->term == T_COND && !refine(b, st, B->cond, tz[k])) { free(st); continue; }
                S = in + (size_t)to * nvd;
                for (v = 0; v < nvd; v++) {
                    Iv j = iv_join(S[v], st[v]);
                    if (j.lo != S[v].lo || j.hi != S[v].hi) {
                        if (++cnt[(size_t)to * nvd + v] > LIMIT) j = iv_full();
                        S[v] = j; dirty[to] = 1; changed = 1;
                    }
                }
                if (!seen[to]) { seen[to] = 1; dirty[to] = 1; changed = 1; }
                free(st);
            }
        }
        // a reset finds the registers as the program left them
        if (!changed) {
            Iv *S = in;
            int v;
            for (b = 0; b < nblk; b++) if (blks[b].reach && seen[b]) for (v = 0; v < nvd; v++) g[v] = iv_join(g[v], in[(size_t)b * nvd + v]);
            for (v = 0; v < nvd; v++) {
                Iv j = iv_join(S[v], g[v]);
                if (j.lo != S[v].lo || j.hi != S[v].hi) { S[v] = j; dirty[0] = 1; changed = 1; }
            }
        }
    }
    for (x = 0; x < MDATAS + narr + 2; x++) {
        Iv r;
        if (vd[x] < 0) continue;
        r = g[vd[x]];
        if (!iv_none(r) && r.lo >= 0 && iv_bits(r.hi) < NU) v_bits[x] = iv_bits(r.hi) ? iv_bits(r.hi) : 1;
    }
    // the base of a circular buffer wraps: only the bits of the index count
    for (i = 0; i < narr; i++) if (rot_dir[i]) v_bits[base_var(i)] = clog2(arrs[i].size) ? clog2(arrs[i].size) : 1;
    free(in); free(cnt); free(out); free(g); free(aiv); free(acnt); free(niv); free(dirty); free(seen);
}

// ----------------------------------------------------------------------------
// step 3: the steps of a block ---------------------------------------------------------
// ----------------------------------------------------------------------------

typedef struct { int arr, step, idx; } Port;
static Port *rports; static int nrport, crport;     // the array reads of the block being scheduled
static int *mul_steps, nmul, cmul;                   // the steps its products take
static int *sch_lastw, *sch_maxr, *sch_stamp;        // by array, in the block being scheduled
static int has_mul, has_burst;
static int *ula_steps, nula, cula;                   // the steps SAPHO's arithmetic unit is taken
static char ula_has[NOPCODES + 8];                   // the unit's operations the circuit uses
static int has_ula;

// A step that waits for a link's partner has nothing else in it: the state
// stays there for a number of clocks nobody knows, so no value may be
// computed in it and no division may be on its way through it
static int *wait_steps, nwait, cwait;

static int is_wait(int s)
{
    int i;
    for (i = 0; i < nwait; i++) if (wait_steps[i] == s) return 1;
    return 0;
}

static void add_wait(int s)
{
    if (nwait == cwait) { cwait = cwait ? 2 * cwait : 16; wait_steps = xgrow(wait_steps, (size_t)cwait * sizeof *wait_steps); }
    wait_steps[nwait++] = s;
}

static int ula_free(int s0, int s1)
{
    int i;
    for (i = 0; i < nula; i++) if (ula_steps[i] >= s0 && ula_steps[i] <= s1) return 0;
    for (i = s0; i <= s1; i++) if (is_wait(i)) return 0;
    return 1;
}

static int stable(int n) { int k = nodes[n].k; return k == K_CONST || k == K_VAR || k == K_ACCIN || k == K_STKIN; }

static void sch_arr(int a)
{
    if (sch_stamp[a] != cur_blk) { sch_stamp[a] = cur_blk; sch_lastw[a] = -1; sch_maxr[a] = -1; }
}

static int port_free(int a, int step, int idx)
{
    int i;
    for (i = 0; i < nrport; i++) if (rports[i].arr == a && rports[i].step == step && rports[i].idx != idx) return 0;
    return 1;
}

static void port_take(int a, int step, int idx)
{
    if (nrport == crport) { crport = crport ? 2 * crport : 64; rports = xgrow(rports, (size_t)crport * sizeof *rports); }
    rports[nrport].arr = a; rports[nrport].step = step; rports[nrport].idx = idx; nrport++;
}

static int mul_free(int step)
{
    int i;
    for (i = 0; i < nmul; i++) if (mul_steps[i] == step) return 0;
    return 1;
}

// the step and the delay an operand of a node of step s gives it
static double arg_t(int a, int s) { return (a >= 0 && nodes[a].step == s) ? nodes[a].t : 0.0; }

static void sch_node(int n)
{
    Node *N = &nodes[n];
    int s = 0;
    double t, c;
    switch (N->k) {
    case K_CONST: case K_VAR: case K_ACCIN: N->step = 0; N->t = 0; return;
    case K_STKIN: N->step = 0; N->t = 0.5; return;
    case K_IN: case K_CAD: case K_BWORD: return;        // its effect gives the step
    case K_ARD: {
        int a = N->arr, as;
        sch_arr(a);
        as = nodes[N->a].step;
        if (as < sch_lastw[a] + 1) as = sch_lastw[a] + 1;          // after the write before it
        if (arg_t(N->a, as) > CHAIN - 1.0) as++;
        while (!port_free(a, as, N->a) || is_wait(arrs[a].async ? as : as + 1)) as++;
        port_take(a, as, N->a);
        N->astep = as;
        if (arrs[a].async) { N->step = as; N->t = arg_t(N->a, as) + 1.0; }
        else               { N->step = as + 1; N->t = 0.3; }
        if (N->step > sch_maxr[a]) sch_maxr[a] = N->step;
        return;
    }
    }
    s = nodes[N->a].step;
    if (N->b >= 0 && nodes[N->b].step > s) s = nodes[N->b].step;
    c = (unit_cost > 0 && ula_code(N->op, NULL, NULL)) ? unit_cost : op_cost(N->op);
    t = arg_t(N->a, s);
    if (arg_t(N->b, s) > t) t = arg_t(N->b, s);
    if (t > 0 && t + c > CHAIN) { s++; t = 0; }
    if (ula_code(N->op, NULL, NULL)) {
        int lat, k;
        (void)ula_code(N->op, NULL, &lat);
        while (!ula_free(s, s + lat)) { s++; t = 0; }
        for (k = s; k <= s + lat; k++) {
            if (nula == cula) { cula = cula ? 2 * cula : 64; ula_steps = xgrow(ula_steps, (size_t)cula * sizeof *ula_steps); }
            ula_steps[nula++] = k;
        }
        has_ula = 1; ula_has[N->op] = 1;
        N->astep = s; N->step = s + lat; N->t = lat ? c : t + c;
        return;
    }
    while (is_wait(s)) { s++; t = 0; }
    if (N->k == K_OP2 && N->op == MLT) {
        while (!mul_free(s) || is_wait(s)) { s++; t = 0; }
        if (nmul == cmul) { cmul = cmul ? 2 * cmul : 64; mul_steps = xgrow(mul_steps, (size_t)cmul * sizeof *mul_steps); }
        mul_steps[nmul++] = s;
        has_mul = 1;
    }
    N->step = s; N->t = t + c;
}

static int nstep(int n) { return n >= 0 ? nodes[n].step : 0; }

static void schedule(int b)
{
    Blk *B = &blks[b];
    int n, e = B->e0, last_io = -1, L = 0, i;
    int top = -1;               // the last step with a value or an effect in it so far

    cur_blk = b;
    nrport = 0; nmul = 0; nula = 0; nwait = 0;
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
                while (is_wait(nodes[E->val].step)) nodes[E->val].step++;
                E->step = last_io = nodes[E->val].step;
                break;
            case E_OUT:
                E->step = nstep(E->val);
                if (E->step <= last_io) E->step = last_io + 1;
                while (is_wait(E->step)) E->step++;
                last_io = E->step;
                break;
            case E_TOM:
                // the word is offered in one step, as an output is; the wait
                // is a step of its own after everything placed so far
                E->step = nstep(E->val);
                if (E->step <= last_io) E->step = last_io + 1;
                while (is_wait(E->step)) E->step++;
                E->wstep = ((top > E->step) ? top : E->step) + 1;
                add_wait(E->wstep);
                last_io = E->wstep;
                break;
            case E_BOT: case E_BIN: case E_TMB: case E_CDB:
                // the pointer and the count are loaded in one step, and the
                // burst runs in a step of its own, as a wait does
                sch_arr(E->arr);
                E->step = nstep(E->val);
                if (E->step <= last_io) E->step = last_io + 1;
                while (is_wait(E->step)) E->step++;
                E->wstep = ((top > E->step) ? top : E->step) + 1;
                add_wait(E->wstep);
                last_io = E->wstep;
                if (E->k == E_BIN || E->k == E_CDB) { sch_lastw[E->arr] = E->wstep; nodes[E->aux].step = E->wstep; nodes[E->aux].t = 0; }
                else if (E->wstep > sch_maxr[E->arr]) sch_maxr[E->arr] = E->wstep;
                has_burst = 1;
                break;
            case E_CAD:
                E->wstep = ((top > last_io) ? top : last_io) + 1;
                add_wait(E->wstep);
                nodes[E->val].step = E->step = last_io = E->wstep; nodes[E->val].t = 0;
                break;
            case E_AWR: {
                int a = E->at;
                sch_arr(a);
                E->step = nstep(E->idx);
                if (nstep(E->val) > E->step) E->step = nstep(E->val);
                if (sch_maxr[a] > E->step) E->step = sch_maxr[a];              // not before a read that came first
                if (sch_lastw[a] + 1 > E->step) E->step = sch_lastw[a] + 1;    // one write a step
                while (is_wait(E->step)) E->step++;
                sch_lastw[a] = E->step;
                break;
            }
            case E_VARW: E->step = nstep(E->val); break;
            }
            if (E->k != E_VARW || E->live) {
                int es = (E->k == E_TOM || E->k >= E_BOT) ? E->wstep : E->step;
                if (es > L) L = es;
                if (es > top) top = es;
            }
            e++;
        }
        if (n < B->n1 && nodes[n].need && nodes[n].k != K_IN && nodes[n].k != K_CAD) {
            sch_node(n);
            if (nodes[n].step > L) L = nodes[n].step;
            if (!stable(n) && nodes[n].step > top) top = nodes[n].step;
        }
    }
    // with #CKSTEP the test of a jump counts as an operation: a word of a port, or
    // a result with no room left in its step, is tested in the next one
    if (CKSTEP > 1 && B->cond >= 0 && nodes[B->cond].step == L && nodes[B->cond].t + 1.0 > CHAIN) L++;
    B->nsteps = L + 1;

    // the step each live variable takes its new value: when the value is
    // there, and not before the last reader of the old one
    {
        int changed = 1;
        for (e = B->e0; e < B->e1; e++) if (effs[e].k == E_VARW && effs[e].live) effs[e].step = stable(effs[e].val) ? 0 : nstep(effs[e].val);
        while (changed) {
            changed = 0;
            for (e = B->e0; e < B->e1; e++) {
                Eff *E = &effs[e];
                int c, f;
                if (E->k != E_VARW || !E->live) continue;
                c = E->step;
                for (n = B->n0; n < B->n1; n++) {
                    Node *N = &nodes[n];
                    if (!N->need) continue;
                    if ((N->a >= 0 && nodes[N->a].k == K_VAR && (int)nodes[N->a].val == E->at) ||
                        (N->b >= 0 && nodes[N->b].k == K_VAR && (int)nodes[N->b].val == E->at))
                        if (N->step > c) c = N->step;
                }
                for (f = B->e0; f < B->e1; f++) {
                    Eff *F = &effs[f];
                    if (F == E || (F->k == E_VARW && !F->live)) continue;
                    if ((F->val >= 0 && nodes[F->val].k == K_VAR && (int)nodes[F->val].val == E->at) ||
                        (F->idx >= 0 && nodes[F->idx].k == K_VAR && (int)nodes[F->idx].val == E->at))
                        if (F->step > c) c = F->step;
                }
                // what the block's end reads: the jump's test, the accumulator, the stack
                {
                    int end = 0;
                    if (B->cond >= 0 && nodes[B->cond].k == K_VAR && (int)nodes[B->cond].val == E->at) end = 1;
                    if (B->live_out && B->accout >= 0 && nodes[B->accout].k == K_VAR && (int)nodes[B->accout].val == E->at) end = 1;
                    for (i = 0; i < B->npush; i++) if (nodes[B->push[i]].k == K_VAR && (int)nodes[B->push[i]].val == E->at) end = 1;
                    if (end && L > c) c = L;
                }
                if (c != E->step) { E->step = c; changed = 1; }
            }
        }
        // a value a variable holds from some step on needs no register of its own
        for (e = B->e0; e < B->e1; e++) {
            Eff *E = &effs[e];
            if (E->k != E_VARW || !E->live || stable(E->val)) continue;
            if (nodes[E->val].alias < 0) nodes[E->val].alias = e;
            else if (E->step < effs[nodes[E->val].alias].step) nodes[E->val].alias = e;
        }
    }
}

// ----------------------------------------------------------------------------
// step 4: the Verilog --------------------------------------------------------------
// ----------------------------------------------------------------------------

static FILE *fo;
static int dry;          // the first pass: only finds which nodes need a register
static int STW;          // bits of the state
static int n_states;

static void P(const char *fmt, ...)
{
    va_list ap;
    if (dry) return;
    va_start(ap, fmt);
    vfprintf(fo, fmt, ap);
    va_end(ap);
}

static int state_of(int b, int step) { return blks[b].s0 + step; }

static const char *lit(u64 w)
{
    static char buf[8][40];
    static int k;
    k = (k + 1) & 7;
    snprintf(buf[k], sizeof buf[k], "%d'h%llx", NU, (unsigned long long)(w & MASK));
    return buf[k];
}

// node n as read in step s of its block
static const char *ref(int n, int s)
{
    static char buf[16][48];
    static int k;
    Node *N = &nodes[n];
    k = (k + 1) & 15;
    switch (N->k) {
    case K_CONST: return lit(N->val);
    case K_VAR:   snprintf(buf[k], sizeof buf[k], "v%d", (int)N->val); return buf[k];
    case K_ACCIN: return "acc";
    }
    if (N->k == K_STKIN || N->step == s) { snprintf(buf[k], sizeof buf[k], "n%d", n); return buf[k]; }
    if (N->alias >= 0 && effs[N->alias].step < s) { snprintf(buf[k], sizeof buf[k], "v%d", effs[N->alias].at); return buf[k]; }
    N->temp = 1;
    if (s > N->last) N->last = s;
    snprintf(buf[k], sizeof buf[k], "t%d", N->treg);
    return buf[k];
}

// the sign bit of node n as read in step s (a literal has no bit select)
static const char *sgn(int n, int s)
{
    static char buf[8][56];
    static int k;
    k = (k + 1) & 7;
    if (nodes[n].k == K_CONST) return ((nodes[n].val >> (NU - 1)) & 1) ? "1'b1" : "1'b0";
    snprintf(buf[k], sizeof buf[k], "%s[%d]", ref(n, s), NU - 1);
    return buf[k];
}

static int log2i(i64 v) { int k = 0; while (((i64)1 << k) < v) k++; return k; }

// the expression of an operation node, its operands read in its own step
static void node_expr(int n)
{
    Node *N = &nodes[n];
    int s = N->step, h = NU - 1;
    const char *a, *b, *na, *nb;
    if (ula_code(N->op, NULL, NULL)) { P("fpu_y"); return; }   // its operands go to the unit, in its first step
    a = N->a >= 0 ? ref(N->a, s) : ""; b = N->b >= 0 ? ref(N->b, s) : "";
    na = N->a >= 0 ? sgn(N->a, s) : ""; nb = N->b >= 0 ? sgn(N->b, s) : "";
    if (N->k == K_OP1) {
        switch (N->op) {
        case NEG: P("%s - %s", lit(0), a); break;
        case ABS: P("%s ? (%s - %s) : %s", na, lit(0), a, a); break;
        case PST: P("%s ? %s : %s", na, lit(0), a); break;
        case NRM: P("$signed(%s + (%s ? %s : %s)) >>> %d", a, na, lit((u64)(NUGAIN - 1)), lit(0), log2i(NUGAIN)); break;
        case INV: P("~%s", a); break;
        case LIN: P("{%d'd0, %s == %s}", NU - 1, a, lit(0)); break;
        case O_FFTREV: {
            int i;
            P("{");
            if (FFTSIZ < NU) P("%s[%d:%d], ", a, h, FFTSIZ);
            for (i = 0; i < FFTSIZ && i < NU; i++) P("%s%s[%d]", i ? ", " : "", a, i);
            P("}");
            break;
        }
        }
        return;
    }
    switch (N->op) {
    case ADD: P("%s + %s", a, b); break;
    case MLT: P("mul_p"); break;
    case SGN: P("%s ? (%s - (%s ? (%s - %s) : %s)) : (%s ? (%s - %s) : %s)", na, lit(0), nb, lit(0), b, b, nb, lit(0), b, b); break;
    case AND: P("%s & %s", a, b); break;
    case ORR: P("%s | %s", a, b); break;
    case XOR: P("%s ^ %s", a, b); break;
    case LAN: P("{%d'd0, (%s != %s) & (%s != %s)}", NU - 1, a, lit(0), b, lit(0)); break;
    case LOR: P("{%d'd0, (%s != %s) | (%s != %s)}", NU - 1, a, lit(0), b, lit(0)); break;
    case LES: P("{%d'd0, $signed(%s) < $signed(%s)}", NU - 1, a, b); break;
    case GRE: P("{%d'd0, $signed(%s) > $signed(%s)}", NU - 1, a, b); break;
    case EQU: P("{%d'd0, %s == %s}", NU - 1, a, b); break;
    case SHL: P("%s << %s", a, b); break;
    case SHR: P("%s >> %s", a, b); break;
    case SRS: P("$signed(%s) >>> %s", a, b); break;
    case MLH: P("mh%d[%d:%d]", n, 2 * NU - 1, NU); break;
    }
}

// A value picked by the state, as an OR of one term a state:
// ({w{st == S}} & value), the form of SAPHO's own muxes (docs/design/README.md).
// A state with no term gives 0, so no input is left at don't care, the test
// of a state is shared by every mux that has it, and a synthesizer packs the
// terms three to a 6-input LUT. Past a dozen terms the OR is cut into wires of
// a dozen each: one expression of 4,000 terms was more than Icarus would parse.
typedef struct { int blk, step; int n1, n2; int st; int burst; int e; } Site;
enum { N_BPTR = -2, N_IN = -3, N_CADW = -4 };    // in place of a node: the burst's pointer, the input pins, the word on a link (of effect e)
enum { M_N1, M_N2, M_CODE, M_ONE };

static int site_ord(const void *a, const void *b) { return ((const Site *)a)->st - ((const Site *)b)->st; }

static void mux_leaf(Site *s, int which, int addr_bits)
{
    int n = (which == M_N2) ? s->n2 : s->n1;
    if (which == M_ONE)  { if (s->burst == 2) P("bt%d", s->e); else P(s->burst ? "b_act" : "1'b1"); return; }
    if (n == N_CADW) { P("cade_dado_%d", effs[s->e].at); return; }
    if (n == N_BPTR) { if (addr_bits) P("b_ptr[%d:0]", addr_bits - 1); else P("b_ptr"); return; }
    if (n == N_IN)   { P("in_sig"); return; }
    if (which == M_CODE) { P("6'd%d", s->n1); return; }
    if (n < 0) P("%s", lit(0));
    else if (addr_bits && nodes[n].k == K_CONST) P("%d'd%llu", addr_bits, (unsigned long long)(nodes[n].val & ((1ull << addr_bits) - 1)));
    else if (addr_bits) P("%s[%d:0]", ref(n, s->step), addr_bits - 1);
    else P("%s", ref(n, s->step));
}

static int mux_n;                       // the group wires made so far

static void mux_terms(Site *s, int i, int j, int w, int which, int addr_bits)
{
    int k;
    for (k = i; k < j; k++) {
        if (k > i) P(" | ");
        if (which == M_ONE && !s[k].burst) { P("(st == %d'd%d)", STW, s[k].st); continue; }
        if (w == 1) P("((st == %d'd%d) & ", STW, s[k].st);
        else        P("({%d{st == %d'd%d}} & ", w, STW, s[k].st);
        mux_leaf(&s[k], which, addr_bits);
        P(")");
    }
}

// "assign <lhs> = <pre>(the value of the state);" for the ns sites of s, w bits wide
static void mux(const char *lhs, const char *pre, int w, Site *s, int ns, int which, int addr_bits)
{
    enum { CH = 12 };
    int i, first, count;
    for (i = 0; i < ns; i++) s[i].st = blks[s[i].blk].s0 + s[i].step;
    qsort(s, (size_t)ns, sizeof *s, site_ord);
    if (ns == 0) { P("assign %s = %s%d'd0;\n", lhs, pre, w); return; }
    if (ns <= CH) { P("assign %s = %s(", lhs, pre); mux_terms(s, 0, ns, w, which, addr_bits); P(");\n"); return; }
    first = mux_n;
    for (i = 0; i < ns; i += CH) {
        P("wire [%d:0] mg%d = ", w - 1, mux_n++);
        mux_terms(s, i, (i + CH < ns) ? i + CH : ns, w, which, addr_bits);
        P(";\n");
    }
    count = mux_n - first;
    while (count > CH) {                // the groups, a dozen to a wire, until a dozen are left
        int nfirst = mux_n, k;
        for (i = 0; i < count; i += CH) {
            P("wire [%d:0] mg%d = ", w - 1, mux_n++);
            for (k = i; k < i + CH && k < count; k++) P("%smg%d", k > i ? " | " : "", first + k);
            P(";\n");
        }
        first = nfirst; count = mux_n - nfirst;
    }
    P("assign %s = %s(", lhs, pre);
    for (i = 0; i < count; i++) P("%smg%d", i ? " | " : "", first + i);
    P(");\n");
}

static int site_cmp(Site *a, int na, int blk, int step, int n1)
{
    int i;
    for (i = 0; i < na; i++) if (a[i].blk == blk && a[i].step == step && a[i].n1 == n1) return 1;
    return 0;
}

static int n_temps, n_vars, n_arr_used, n_arr_bits;

// The values that cross a step share registers: one is free again after the
// last step that reads it, and a block's values are all read inside the block
static void share_temps(void)
{
    int b, n, r, cap = 0, *busy = NULL;       // busy[r]: the last step register r is read in this block
    n_temps = 0;
    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        int s;
        if (!B->reach) continue;
        for (r = 0; r < n_temps; r++) busy[r] = -1;
        for (s = 0; s < B->nsteps; s++)
            for (n = B->n0; n < B->n1; n++) {
                Node *N = &nodes[n];
                if (!N->temp || N->step != s) continue;
                for (r = 0; r < n_temps; r++) if (busy[r] <= s) break;
                if (r == n_temps) {
                    if (n_temps == cap) { cap = cap ? 2 * cap : 16; busy = xgrow(busy, (size_t)cap * sizeof *busy); }
                    n_temps++;
                }
                N->treg = r; busy[r] = N->last;
            }
    }
    free(busy);
}

// ----------------------------------------------------------------------------
// SAPHO's Verilog copied into a file ----------------------------------------------
// ----------------------------------------------------------------------------
// A file that stands alone carries its own copy of what it uses of SAPHO/,
// with every module renamed <name>_<suffix>_<module>, so that it can sit in a
// project beside a SAPHO processor or beside another such file. What only the
// waveform needs (the blocks under YANC_SIM_VIS, which read files of the
// simulation) is left out.

static const char *SUF = "lean";        // the suffix of what is being written: lean, or single
static char **mods;                     // the modules to rename
static int nmods;

static int id_char(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }

// the modules t declares ("module <name>" at the start of a line)
static void mod_names(const char *t)
{
    const char *p;
    for (p = t; (p = strstr(p, "module ")) != NULL; p += 7) {
        const char *q = p + 7, *e;
        if (p != t && p[-1] != '\n') continue;
        for (e = q; id_char(*e); e++) ;
        mods = xgrow(mods, ((size_t)nmods + 1) * sizeof *mods);
        mods[nmods] = zalloc((size_t)(e - q) + 1);
        memcpy(mods[nmods], q, (size_t)(e - q));
        nmods++;
    }
}

// t without what the simulation's waveform needs: the conditionals on
// __ICARUS__, YANC_TRACE and YANC_SIM_VIS are taken as not defined, and the
// others are left as they are. The caller frees the result.
static char *strip_sim(const char *t)
{
    static const char *const off[] = { "__ICARUS__", "YANC_TRACE", "YANC_SIM_VIS", NULL };
    char *o = zalloc(strlen(t) + 2), *w = o;
    int known[64], keep[64], depth = 0, k;
    const char *p = t;
    while (*p) {
        const char *e = strchr(p, '\n'), *q = p;
        size_t n = e ? (size_t)(e - p) + 1 : strlen(p);
        int active = 1, isdir = 0, out = 1;
        for (k = 0; k < depth; k++) if (!keep[k]) active = 0;
        while (*q == ' ' || *q == '\t') q++;
        if (*q == '`') {
            char dir[32] = "", mac[128] = "";
            int kn = 0;
            sscanf(q + 1, "%31[a-z] %127[A-Za-z0-9_]", dir, mac);
            for (k = 0; off[k]; k++) if (!strcmp(mac, off[k])) kn = 1;
            if (!strcmp(dir, "ifdef") || !strcmp(dir, "ifndef")) {
                isdir = 1;
                if (depth < 64) { known[depth] = kn; keep[depth] = kn ? !strcmp(dir, "ifndef") : 1; depth++; }
                out = active && !kn;
            } else if (!strcmp(dir, "else") && depth > 0) {
                isdir = 1;
                active = 1; for (k = 0; k < depth - 1; k++) if (!keep[k]) active = 0;
                if (known[depth - 1]) { keep[depth - 1] = !keep[depth - 1]; out = 0; } else out = active;
            } else if (!strcmp(dir, "endif") && depth > 0) {
                isdir = 1;
                depth--;
                active = 1; for (k = 0; k < depth; k++) if (!keep[k]) active = 0;
                out = active && !known[depth];
            } else if (!strcmp(dir, "define") && kn) { isdir = 1; out = 0; }
        }
        if (!isdir) out = active;
        if (out) { memcpy(w, p, n); w += n; }
        p += n;
    }
    *w = 0;
    return o;
}

// t with its modules renamed, and no carriage return
static void put_renamed(const char *t)
{
    const char *p;
    int i;
    for (p = t; *p; ) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '_') {
            const char *e = p;
            int hit = 0;
            while (id_char(*e) || *e == '$') e++;
            for (i = 0; i < nmods; i++) if ((size_t)(e - p) == strlen(mods[i]) && strncmp(p, mods[i], (size_t)(e - p)) == 0) hit = 1;
            if (hit && (p == t || p[-1] != '`')) P("%s_%s_", prname, SUF);
            P("%.*s", (int)(e - p), p);
            p = e;
        } else if (*p == '\r') p++;
        else { P("%c", *p); p++; }
    }
}

static char *sapho_file(const char *name)
{
    static const char *const cand[] = EXE_HDL_DIRS;
    char *dir = exe_find_dir(cand), path[4096], *t;
    if (!dir) fatal(MSG_LEAN_ERR_OPEN, name);
    snprintf(path, sizeof path, "%s/%s", dir, name);
    t = slurp(path, 1);
    free(dir);
    return t;
}

// SAPHO's arithmetic unit, for a dedicated circuit with float or a division
static void copy_ula(void)
{
    char *raw = sapho_file("ula.v"), *t = strip_sim(raw);
    mod_names(t);
    P("\n// ----------------------------------------------------------------------------\n");
    P("// SAPHO's arithmetic unit (SAPHO/ula.v of YANC %s), its modules renamed -------\n", YANC_VERSION);
    P("// ----------------------------------------------------------------------------\n\n");
    put_renamed(t);
    free(raw); free(t);
}

// ----------------------------------------------------------------------------
// the processor in one file (yanc --single) -------------------------------------------
// ----------------------------------------------------------------------------
// <name>_single.v is the processor asmcomp generated, the same circuit, in a
// file that needs no other: the top, the five files of SAPHO/ with their
// modules renamed, and the two memories with their contents written in them
// in place of the $readmemb of a .mif.

// In module `module` of t, the block that reads the memory's file becomes an
// initial block with the n words, `bits` wide. The caller frees the result.
static char *inline_mem(char *t, const char *module, const u64 *words, int n, int bits)
{
    char key[128], *m, *a, *b, *o, *w;
    int i, k;
    snprintf(key, sizeof key, "\nmodule %s\n", module);
    m = strstr(t, key);
    a = m ? strstr(m, "`ifdef YOSYS") : NULL;
    b = a ? strstr(a, "`endif") : NULL;
    if (!b || strstr(m + 1, "\nendmodule") < a) fatal(MSG_LEAN_ERR_SAPHO, module);
    o = zalloc(strlen(t) + (size_t)n * ((size_t)bits + 40) + 64);
    memcpy(o, t, (size_t)(a - t)); w = o + (a - t);
    w += sprintf(w, "initial begin\n");
    for (i = 0; i < n; i++) {
        w += sprintf(w, "\tmem[%d] = %d'b", i, bits);
        for (k = bits - 1; k >= 0; k--) *w++ = ((words[i] >> k) & 1) ? '1' : '0';
        *w++ = ';'; *w++ = '\n';
    }
    w += sprintf(w, "end");
    strcpy(w, b + 6);
    free(t);
    return o;
}

static void emit_single(void)
{
    static const char *const files[] = { "processor.v", "core.v", "ula.v", "instr_dec.v", "addr_dec.v", NULL };
    char path[4096], key[1100], *top, *t[8], *p;
    int i;

    for (i = 0; files[i]; i++) { char *raw = sapho_file(files[i]); t[i] = strip_sim(raw); free(raw); mod_names(t[i]); }
    t[0] = inline_mem(t[0], "mem_instr", imem, MINSTS, 7 + NBOPER);     // processor.v: NBOPCO is 7
    t[0] = inline_mem(t[0], "mem_data", dmem, MDATAS, NU);

    snprintf(path, sizeof path, "%s/%s.v", prdir, prname);
    { char *raw = slurp(path, 1); top = strip_sim(raw); free(raw); }
    // no file is named: the memories' names are parameters nothing reads now
    for (i = 0; i < 2; i++) {
        p = strstr(top, i ? ".IFILE(\"" : ".DFILE(\"");
        if (p) { char *q = strchr(p + 8, '"'); if (q) memmove(p + 8, q, strlen(q) + 1); }
    }

    P("// %s_single.v -- the SAPHO processor of %s in one file, written by leancomp %s.\n", prname, prname, YANC_VERSION);
    P("// It is the processor of %s.v, the same circuit, and needs no other file:\n", prname);
    P("// the modules of SAPHO/ are here, renamed %s_single_<module>, and the two\n", prname);
    P("// memories have their contents written in them. What the waveform shows of a\n");
    P("// simulation (the source line, the variables) is not here: for that,\n");
    P("// simulate %s.v. Not to be edited: run yanc again.\n\n", prname);
    // the top: its module is <name>_single
    snprintf(key, sizeof key, "module %s (", prname);
    p = strstr(top, key);
    if (!p) fatal(MSG_LEAN_ERR_SAPHO, prname);
    *p = 0;
    put_renamed(top);
    P("module %s_single (", prname);
    put_renamed(p + strlen(key));
    for (i = 0; files[i]; i++) {
        P("\n// ----------------------------------------------------------------------------\n");
        P("// SAPHO/%s of YANC %s, its modules renamed\n", files[i], YANC_VERSION);
        P("// ----------------------------------------------------------------------------\n\n");
        put_renamed(t[i]);
        free(t[i]);
    }
    free(top);
}

// the enable a clocked block takes with #CKSTEP (#270)
static const char *ce_if(void) { return CKSTEP > 1 ? "if (ce) " : ""; }

// the pins of the circuit, those of the processor's top
static void emit_ports(void)
{
    int i;
    P("input  clk, rst,\n");
    if (NIN > 0) P("input  signed [%d:0] in_sig ,\n", NU - 1);
    P("output signed [%d:0] out_sig", NU - 1);
    if (NIN > 0)  P(",\noutput [%d:0] req_in", NIN - 1);
    if (NOUT > 0) P(",\noutput [%d:0] out_en", NOUT - 1);
    // the links, with the pins of the processor's top (hdl.c)
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) P(",\noutput toma_%d,\ninput  valeu_%d", i, i);
        if (BIT(CADS, i)) P(",\noutput cade_%d,\ninput  taqui_%d,\ninput  signed [%d:0] cade_dado_%d", i, i, NU - 1, i);
    }
    if (TOMS) P(",\noutput signed [%d:0] toma_dado", NU - 1);
    if (PIN_TMB) P(",\noutput toma_vld,\noutput toma_fim");
    if (PIN_CDB) for (i = 0; i < 64; i++) if (BIT(CADS, i)) P(",\ninput  cade_vld_%d,\ninput  cade_fim_%d", i, i);
    P(");\n\n");
}

// The counted step (#CKSTEP, #270, docs/design/counted-step.md): the circuit on
// a clock faster than its logic. It steps once every CKSTEP clocks, as the
// processor does, between the modules the processor has at its pins
// (SAPHO/processor.v, copied after the circuit). The top holds the timing
// constraint and one instance, p_<name>, which names the paths for it.
static void emit_step_top(void)
{
    char inst[1100];
    int nl = NLINK > 0 ? NLINK : 1, i, io = NIN > 0 ? NIN : 1, oo = NOUT > 0 ? NOUT : 1;
    snprintf(inst, sizeof inst, "p_%s_lean", prname);
    ck_step_sdc(fo, inst, CKSTEP, NIN > 0);
    P("module %s_lean (\n\n", prname);
    emit_ports();
    P("%s_lean_step %s (.clk(clk), .rst(rst)", prname, inst);
    if (NIN > 0)  P(", .in_sig(in_sig), .req_in(req_in)");
    P(", .out_sig(out_sig)");
    if (NOUT > 0) P(", .out_en(out_en)");
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) P(",\n    .toma_%d(toma_%d), .valeu_%d(valeu_%d)", i, i, i, i);
        if (BIT(CADS, i)) P(",\n    .cade_%d(cade_%d), .taqui_%d(taqui_%d), .cade_dado_%d(cade_dado_%d)", i, i, i, i, i, i);
        if (BIT(CADS, i) && PIN_CDB) P(", .cade_vld_%d(cade_vld_%d), .cade_fim_%d(cade_fim_%d)", i, i, i, i);
    }
    if (TOMS)    P(",\n    .toma_dado(toma_dado)");
    if (PIN_TMB) P(", .toma_vld(toma_vld), .toma_fim(toma_fim)");
    P(");\n\nendmodule\n\n");

    P("module %s_lean_step (\n\n", prname);
    emit_ports();
    P("wire ce, first, rq_ce, c_rst, itr_p, itr_s, req, chg_q, oen_q;\n");
    P("wire [%d:0] c_in, c_out;\nwire [%d:0] c_req, rq_a;\nwire [%d:0] c_oen, oen_a;\n", NU - 1, io - 1, oo - 1);
    P("wire [%d:0] valeu, taqui, vld, fim, taqui_h, vld_h, fim_h, valeu_s, taqui_s, vld_s, fim_s;\n", nl - 1);
    P("wire [%d:0] dado, dado_h, dado_s;\n", nl * NU - 1);
    for (i = 0; i < nl; i++) {
        P("assign valeu[%d] = ", i); if (BIT(TOMS, i)) P("valeu_%d;\n", i); else P("1'b0;\n");
        if (BIT(CADS, i)) P("assign taqui[%d] = taqui_%d;\nassign dado[%d:%d] = cade_dado_%d;\n", i, i, (i + 1) * NU - 1, i * NU, i);
        else              P("assign taqui[%d] = 1'b0;\nassign dado[%d:%d] = 0;\n", i, (i + 1) * NU - 1, i * NU);
        if (BIT(CADS, i) && PIN_CDB) P("assign vld[%d] = cade_vld_%d;\nassign fim[%d] = cade_fim_%d;\n", i, i, i, i);
        else                         P("assign vld[%d] = 1'b0;\nassign fim[%d] = 1'b0;\n", i, i);
    }
    P("\n%s_lean_step_fast #(.N(%d), .NUBITS(%d), .NLINK(%d), .NCADS(%d'b", prname, CKSTEP, NU, nl, nl);
    for (i = nl - 1; i >= 0; i--) P("%c", (PIN_CDB && BIT(CADS, i) && BIT(LSYNC, i)) ? '1' : '0');
    P("))\n    fast(clk, rst, ce, first, rq_ce, req, %s, c_in, 1'b0, itr_p, taqui, dado, vld, fim, taqui_h, dado_h, vld_h, fim_h);\n", NIN > 0 ? "in_sig" : lit(0));
    P("%s_lean_step_hold #(.NUBITS(%d), .NLINK(%d), .HITR(0), .TOMS(%d'b", prname, NU, nl, nl);
    for (i = nl - 1; i >= 0; i--) P("%c", BIT(TOMS, i) ? '1' : '0');
    P("), .CADS(%d'b", nl);
    for (i = nl - 1; i >= 0; i--) P("%c", BIT(CADS, i) ? '1' : '0');
    P("), .LSYNC(%d'b", nl);
    for (i = nl - 1; i >= 0; i--) P("%c", BIT(LSYNC, i) ? '1' : '0');
    P("))\n    hold(clk, ce, rst, 1'b0, valeu, taqui_h, dado_h, vld_h, fim_h, c_rst, itr_s, valeu_s, taqui_s, dado_s, vld_s, fim_s);\n");
    if (NIN > 0) P("%s_lean_step_req #(%d) rq(clk, rq_ce, c_rst, |c_req, c_req, req, rq_a);\nassign req_in = rq_a & {%d{req}};\n", prname, io, io);
    else         P("assign req = 1'b0;\n");
    P("%s_lean_step_out #(%d, %d) oreg(clk, ce, c_rst, |c_oen, 1'b0, c_out, c_oen, oen_q, chg_q, out_sig, oen_a);\n", prname, NU, oo);
    if (NOUT > 0) P("assign out_en = oen_a & {%d{oen_q}};\n", oo);
    else          P("assign c_oen = 1'b0;\n");
    if (PIN_TMB)  P("wire c_vld;\nassign toma_vld = c_vld & first;\n");
    P("\n%s_lean_core core(.ce(ce), .clk(clk), .rst(c_rst)", prname);
    if (NIN > 0)  P(", .in_sig(c_in), .req_in(c_req)");
    P(", .out_sig(c_out)");
    if (NOUT > 0) P(", .out_en(c_oen)");
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) P(",\n    .toma_%d(toma_%d), .valeu_%d(valeu_s[%d])", i, i, i, i);
        if (BIT(CADS, i)) P(",\n    .cade_%d(cade_%d), .taqui_%d(taqui_s[%d]), .cade_dado_%d(dado_s[%d:%d])", i, i, i, i, i, (i + 1) * NU - 1, i * NU);
        if (BIT(CADS, i) && PIN_CDB) P(", .cade_vld_%d(vld_s[%d]), .cade_fim_%d(fim_s[%d])", i, i, i, i);
    }
    if (TOMS)    P(",\n    .toma_dado(toma_dado)");
    if (PIN_TMB) P(", .toma_vld(c_vld), .toma_fim(toma_fim)");
    P(");\n\nendmodule\n\n");
}

// the modules of the counted step, from SAPHO/processor.v
static void copy_step(void)
{
    char *raw = sapho_file("processor.v"), *t = strip_sim(raw), *a, *b;
    a = strstr(t, "\nmodule step_fast");
    b = a ? strstr(a, "\nmodule processor") : NULL;
    if (!b) fatal(MSG_LEAN_ERR_SAPHO, "step_fast");
    *b = 0;
    b = strstr(a, "\n// ****");                  // the title of what follows them
    if (b) *b = 0;
    mod_names(a + 1);
    P("\n// ----------------------------------------------------------------------------\n");
    P("// the counted step's modules (SAPHO/processor.v of YANC %s), renamed --------\n", YANC_VERSION);
    P("// ----------------------------------------------------------------------------\n");
    put_renamed(a);
    free(raw); free(t);
}

static void emit(void)
{
    int b, n, e, i, a, s;
    int SPW = clog2(DDEPTH + 1), RPW = clog2(SDEPTH + 1);
    Site *st = zalloc((2 * (size_t)nnode + (size_t)neff + 2) * sizeof *st);
    char lhs[1100];
    int ns;

    mux_n = 0;

    P("// %s_lean.v -- the dedicated circuit of %s, written by leancomp %s (#266).\n", prname, prname, YANC_VERSION);
    P("// It does on the ports what the processor in %s.v does, with no processor:\n", prname);
    P("// the same values in the same order, in fewer cycles. Not to be edited:\n");
    P("// run yanc again.\n\n");
    if (CKSTEP > 1) { emit_step_top(); P("module %s_lean_core (\n\ninput  ce,\n", prname); emit_ports(); }
    else            { P("module %s_lean (\n\n", prname); emit_ports(); }

    // The links (docs/design/toma-and-cade-links.md): my bit T of a link I
    // write and C of one I read, and the partner's bit as I see it, through
    // two flip-flops unless the link is #LKSYNC. The word offered stays in a
    // register while it waits.
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) {
            P("reg rT%d = 1'b0;\nassign toma_%d = rT%d;\n", i, i, i);
            if (BIT(LSYNC, i)) P("wire pc%d = valeu_%d;\n", i, i);
            else P("reg pa%d = 1'b0;\nreg pc%d = 1'b0;\nalways @(posedge clk) %sbegin pa%d <= valeu_%d; pc%d <= pa%d; end\n", i, i, ce_if(), i, i, i, i);
        }
        if (BIT(CADS, i)) {
            P("reg rC%d = 1'b0;\nassign cade_%d = rC%d;\n", i, i, i);
            if (BIT(LSYNC, i)) P("wire pt%d = taqui_%d;\n", i, i);
            else P("reg pb%d = 1'b0;\nreg pt%d = 1'b0;\nalways @(posedge clk) %sbegin pb%d <= taqui_%d; pt%d <= pb%d; end\n", i, i, ce_if(), i, i, i, i);
        }
    }
    if (TOMS) P("reg [%d:0] toma_dado_r = 0;\nassign toma_dado = toma_dado_r;\n", NU - 1);
    if (PIN_TMB) P("reg toma_vld_r = 1'b0;\nreg toma_fim_r = 1'b0;\nassign toma_vld = toma_vld_r;\nassign toma_fim = toma_fim_r;\n");
    if (TOMS || CADS) P("\n");
    // the bursts: where the next word is, how many are left, the last one read
    if (has_burst) {
        P("reg [%d:0] b_ptr = 0;\nreg [%d:0] b_cnt = 0;\nreg [%d:0] b_word = 0;\nreg b_vld = 1'b0;\nwire b_act = (b_cnt != %s) & ~b_cnt[%d];\n",
          NU - 1, NU - 1, NU - 1, lit(0), NU - 1);
        // the link bursts: a word offered and not taken yet; the first word
        // went and, on a _sync link, the rest stream; the word at the pointer
        // is out of a registered memory; the reader takes no more; the
        // stream's word on its way is the last
        if (PIN_TMB || PIN_CDB) P("reg b_wt = 1'b0;\nreg b_hs = 1'b0;\nreg b_rdy = 1'b0;\nreg b_stop = 1'b0;\nreg b_lst = 1'b0;\n");
        // a burst cade takes a word: the partner offers one, or, on a _sync
        // link past the first word, its valid bit is up
        for (b = 0; b < nblk; b++) {
            if (!blks[b].reach) continue;
            for (e = blks[b].e0; e < blks[b].e1; e++) if (effs[e].k == E_CDB) {
                int k = effs[e].at;
                P("wire bt%d = ~b_stop & b_act & ((pt%d != rC%d)", e, k, k);
                if (BIT(LSYNC, k)) P(" | (b_hs & cade_vld_%d)", k);
                P(");\n");
            }
        }
        P("\n");
    }

    // the state, the registers ---------------------------------------------
    P("reg [%d:0] st = 0;\n", STW - 1);
    if (has_acc) P("reg [%d:0] acc = 0;\n", NU - 1);
    if (has_stk) { P("reg [%d:0] stk [0:%d];\nreg [%d:0] sp = 0;\n", NU - 1, DDEPTH - 1, SPW - 1); }
    if (has_ret) {
        if (SDEPTH > 1) P("reg [%d:0] rstk [0:%d];\nreg [%d:0] rsp = 0;\n", STW - 1, SDEPTH - 1, RPW - 1);
        else            P("reg [%d:0] ret0 = 0;\n", STW - 1);
    }
    P("reg [%d:0] out_r = 0;\n", NU - 1);
    if (NOUT > 0) P("reg [%d:0] out_en_r = 0;\n", NOUT - 1);
    // A variable is v<address>. One that needs fewer bits than the word has
    // a register r<address> of those bits, and v<address> is it with zeros above
    n_vars = 0;
    for (i = 0; i < MDATAS + narr; i++) {
        int w = v_bits[i];
        u64 init = (i < MDATAS) ? dmem[i] : 0;
        if (i < MDATAS ? !(arr_of[i] < 0 && v_written[i] && v_read[i]) : !rot_dir[i - MDATAS]) continue;
        if (w > 0 && w < NU) P("reg [%d:0] r%d = %d'h%llx;\nwire [%d:0] v%d = {%d'd0, r%d};", w - 1, i, w, (unsigned long long)(init & ((1ull << w) - 1)), NU - 1, i, NU - w, i);
        else                 P("reg [%d:0] v%d = %s;", NU - 1, i, lit(init));
        if (i >= MDATAS) P("   // the base of %s", arrs[i - MDATAS].name);
        P("\n");
        n_vars += (w > 0 && w < NU) ? w : NU;
    }
    for (n = 0; n < n_temps; n++) P("reg [%d:0] t%d = 0;\n", NU - 1, n);
    P("\n");

    // the memories ---------------------------------------------------------
    n_arr_used = 0; n_arr_bits = 0;
    for (a = 0; a < narr; a++) {
        Arr *A = &arrs[a];
        int aw = clog2(A->size) ? clog2(A->size) : 1, zero = 1;
        if (!A->used) continue;
        n_arr_used++; n_arr_bits += A->size * NU;
        P("reg [%d:0] %s [0:%d];\n", NU - 1, A->name, A->size - 1);
        P("wire [%d:0] %s_ra;\n", aw - 1, A->name);
        if (A->async) P("wire [%d:0] %s_rd = %s[%s_ra];\n", NU - 1, A->name, A->name, A->name);
        else          P("reg [%d:0] %s_rd = 0;\nalways @(posedge clk) %s%s_rd <= %s[%s_ra];\n", NU - 1, A->name, ce_if(), A->name, A->name, A->name);
        for (i = 0; i < A->size; i++) if (dmem[A->base + i] != 0) zero = 0;
        if (zero) P("integer %s_i;\ninitial for (%s_i = 0; %s_i < %d; %s_i = %s_i + 1) %s[%s_i] = %s;\n",
                    A->name, A->name, A->name, A->size, A->name, A->name, A->name, A->name, lit(0));
        else {
            P("initial begin\n");
            for (i = 0; i < A->size; i++) P("    %s[%d] = %s;\n", A->name, i, lit(dmem[A->base + i]));
            P("end\n");
        }
        if (A->written) {
            P("wire %s_we;\nwire [%d:0] %s_wa;\nwire [%d:0] %s_wd;\n", A->name, aw - 1, A->name, NU - 1, A->name);
            P("always @(posedge clk) %sif (%s_we) %s[%s_wa] <= %s_wd;\n", ce_if(), A->name, A->name, A->name, A->name);
        }
        P("\n");
    }
    if (has_mul) P("wire [%d:0] mul_a;\nwire [%d:0] mul_b;\nwire [%d:0] mul_p = mul_a * mul_b;\n\n", NU - 1, NU - 1, NU - 1);
    if (has_ula) {
        P("wire [5:0] fpu_op;\nwire [%d:0] fpu_a;\nwire [%d:0] fpu_b;\nwire [%d:0] fpu_y;\n", NU - 1, NU - 1, NU - 1);
        P("%s_lean_ula #(.NUBITS(%d), .NBMANT(%d), .NBEXPO(%d), .NUGAIN(1), .FROUND(%d)", prname, NU, NBMANT, NBEXPO, FROUND);
        for (i = 0; i < NOPCODES + 8; i++) if (ula_has[i]) P(", .%s(1)", ula_param(i));
        P(")\n    fpu (.op(fpu_op), .in1(fpu_a), .in2(fpu_b), .out(fpu_y), .out_fast(), .fj_ok(), .fj_nz(), .fi_ok(), .fi_idx(), .clk(clk), .ce(%s), .inc(1'b0));\n\n", CKSTEP > 1 ? "ce" : "1'b1");
    }

    // the operations -------------------------------------------------------
    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        if (!B->reach) continue;
        for (n = B->n0; n < B->n1; n++) {
            Node *N = &nodes[n];
            if (!N->need && N->k != K_IN && N->k != K_CAD && N->k != K_BWORD) continue;
            switch (N->k) {
            case K_STKIN: P("wire [%d:0] n%d = stk[sp - %d'd%d];\n", NU - 1, n, SPW, (int)N->val + 1); break;
            case K_IN:    P("wire [%d:0] n%d = in_sig;\n", NU - 1, n); break;
            case K_CAD:   P("wire [%d:0] n%d = cade_dado_%d;\n", NU - 1, n, (int)N->val); break;
            case K_BWORD: P("wire [%d:0] n%d = b_word;\n", NU - 1, n); break;
            case K_ARD:   P("wire [%d:0] n%d = %s_rd;\n", NU - 1, n, arrs[N->arr].name); break;
            case K_OP2:
                if (N->op == MLH) P("wire signed [%d:0] mh%d = $signed(%s) * $signed(%s);\n", 2 * NU - 1, n, ref(N->a, N->step), ref(N->b, N->step));
                /* fall through */
            case K_OP1:
                P("wire [%d:0] n%d = ", NU - 1, n); node_expr(n); P(";\n");
                break;
            }
        }
    }
    P("\n");

    // the ports of each memory, by state -------------------------------------
    for (a = 0; a < narr; a++) {
        Arr *A = &arrs[a];
        int aw = clog2(A->size) ? clog2(A->size) : 1;
        if (!A->used) continue;
        ns = 0;
        for (b = 0; b < nblk; b++) {
            if (!blks[b].reach) continue;
            for (n = blks[b].n0; n < blks[b].n1; n++)
                if (nodes[n].need && nodes[n].k == K_ARD && nodes[n].arr == a && !site_cmp(st, ns, b, nodes[n].astep, nodes[n].a)) {
                    st[ns].burst = 0; st[ns].blk = b; st[ns].step = nodes[n].astep; st[ns].n1 = nodes[n].a; ns++;
                }
            for (e = blks[b].e0; e < blks[b].e1; e++)      // a burst out reads at its pointer
                if ((effs[e].k == E_BOT || effs[e].k == E_TMB) && effs[e].arr == a) { st[ns].burst = 0; st[ns].blk = b; st[ns].step = effs[e].wstep; st[ns].n1 = N_BPTR; ns++; }
        }
        snprintf(lhs, sizeof lhs, "%s_ra", A->name); mux(lhs, "", aw, st, ns, M_N1, aw);
        if (!A->written) continue;
        ns = 0;
        for (b = 0; b < nblk; b++) {
            if (!blks[b].reach) continue;
            for (e = blks[b].e0; e < blks[b].e1; e++)
                if (effs[e].k == E_AWR && effs[e].at == a) { st[ns].burst = 0; st[ns].blk = b; st[ns].step = effs[e].step; st[ns].n1 = effs[e].idx; st[ns].n2 = effs[e].val; ns++; }
                else if (effs[e].k == E_BIN && effs[e].arr == a) { st[ns].burst = 1; st[ns].blk = b; st[ns].step = effs[e].wstep; st[ns].n1 = N_BPTR; st[ns].n2 = N_IN; ns++; }
                else if (effs[e].k == E_CDB && effs[e].arr == a) { st[ns].burst = 2; st[ns].e = e; st[ns].blk = b; st[ns].step = effs[e].wstep; st[ns].n1 = N_BPTR; st[ns].n2 = N_CADW; ns++; }
        }
        snprintf(lhs, sizeof lhs, "%s_we", A->name); mux(lhs, "~rst & ", 1, st, ns, M_ONE, 0);
        snprintf(lhs, sizeof lhs, "%s_wa", A->name); mux(lhs, "", aw, st, ns, M_N1, aw);
        snprintf(lhs, sizeof lhs, "%s_wd", A->name); mux(lhs, "", NU, st, ns, M_N2, 0);
    }
    if (has_mul) {
        ns = 0;
        for (b = 0; b < nblk; b++) {
            if (!blks[b].reach) continue;
            for (n = blks[b].n0; n < blks[b].n1; n++)
                if (nodes[n].need && nodes[n].k == K_OP2 && nodes[n].op == MLT) { st[ns].burst = 0; st[ns].blk = b; st[ns].step = nodes[n].step; st[ns].n1 = nodes[n].a; st[ns].n2 = nodes[n].b; ns++; }
        }
        mux("mul_a", "", NU, st, ns, M_N1, 0);
        mux("mul_b", "", NU, st, ns, M_N2, 0);
    }
    if (has_ula) {
        // the unit's operation by state (0 where nothing uses it), and its
        // operands in the step an operation starts: a one-operand operation
        // takes it where the accumulator was, in2
        Site *so = zalloc((2 * (size_t)nnode + 2) * sizeof *so);
        int nso = 0;
        ns = 0;
        for (b = 0; b < nblk; b++) {
            if (!blks[b].reach) continue;
            for (n = blks[b].n0; n < blks[b].n1; n++) {
                Node *N = &nodes[n];
                int start, lat, c;
                if (!N->need || (N->k != K_OP1 && N->k != K_OP2) || !(c = ula_code(N->op, &start, &lat))) continue;
                if (lat && start) { so[nso].blk = b; so[nso].step = N->astep; so[nso].n1 = start; nso++; }
                so[nso].blk = b; so[nso].step = N->step; so[nso].n1 = c; nso++;
                st[ns].burst = 0; st[ns].blk = b; st[ns].step = N->astep;
                st[ns].n1 = (N->k == K_OP2) ? N->a : -1; st[ns].n2 = (N->k == K_OP2) ? N->b : N->a; ns++;
            }
        }
        mux("fpu_op", "", 6, so, nso, M_CODE, 0);
        mux("fpu_a", "", NU, st, ns, M_N1, 0);
        mux("fpu_b", "", NU, st, ns, M_N2, 0);
        free(so);
    }
    P("\n");

    // the input requests ----------------------------------------------------
    // none under reset: the first state may read, and the word would be lost
    if (NIN > 0) {
        for (i = 0; i < NIN; i++) {
            ns = 0;
            for (b = 0; b < nblk; b++) {
                if (!blks[b].reach) continue;
                for (e = blks[b].e0; e < blks[b].e1; e++)
                    if (effs[e].k == E_IN && effs[e].at == i) { st[ns].burst = 0; st[ns].blk = b; st[ns].step = effs[e].step; ns++; }
                    else if (effs[e].k == E_BIN && effs[e].at == i) { st[ns].burst = 1; st[ns].blk = b; st[ns].step = effs[e].wstep; ns++; }
            }
            snprintf(lhs, sizeof lhs, "req_in[%d]", i); mux(lhs, "~rst & ", 1, st, ns, M_ONE, 0);
        }
    }
    P("assign out_sig = out_r;\n");
    if (NOUT > 0) P("assign out_en = out_en_r;\n");
    P("\n");

    // the state machine -----------------------------------------------------
    P("always @(posedge clk) %sbegin\n", ce_if());
    if (NOUT > 0) P("    out_en_r <= %d'd0;\n", NOUT);
    if (PIN_TMB)  P("    toma_vld_r <= 1'b0;\n");
    P("    if (rst) begin\n        st <= %d'd%d;\n", STW, state_of(0, 0));
    if (has_acc) P("        acc <= %s;\n", lit(0));
    if (has_stk) P("        sp <= %d'd0;\n", SPW);
    if (has_ret && SDEPTH > 1) P("        rsp <= %d'd0;\n", RPW);
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) P("        rT%d <= 1'b0;\n", i);
        if (BIT(CADS, i)) P("        rC%d <= 1'b0;\n", i);
    }
    if (has_burst) P("        b_cnt <= %s;\n        b_vld <= 1'b0;\n", lit(0));
    if (PIN_TMB) P("        toma_fim_r <= 1'b0;\n");
    P("    end else case (st)\n");
    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        if (!B->reach) continue;
        for (s = 0; s < B->nsteps; s++) {
            int last = (s == B->nsteps - 1), waits = 0;
            P("    %d'd%d: begin   // instructions %d to %d", STW, state_of(b, s), B->first, B->last);
            if (B->nsteps > 1) P(", step %d", s);
            P("\n");
            // a step that waits for a link's partner: nothing happens until it answers
            for (e = B->e0; e < B->e1; e++) {
                Eff *E = &effs[e];
                if (E->k == E_TOM && E->wstep == s) { P("        if (pc%d == rT%d) begin   // taken\n", E->at, E->at); waits = 1; }
                if (E->k == E_CAD && E->wstep == s) { P("        if (pt%d != rC%d) begin   // offered\n        rC%d <= ~rC%d;\n", E->at, E->at, E->at, E->at); waits = 1; }
                // a burst: a word a clock while there are words left, and
                // the step ends when the last one is through
                if ((E->k == E_BOT || E->k == E_BIN) && E->wstep == s) {
                    int sync = (E->k == E_BOT) && !arrs[E->arr].async;
                    P("        if (b_act) begin\n            b_ptr <= b_ptr + %d'd1;\n            b_cnt <= b_cnt - %d'd1;\n", NU, NU);
                    if (E->k == E_BIN) P("            b_word <= in_sig;\n");
                    if (E->k == E_BOT && !sync) { P("            out_r <= %s_rd;\n", arrs[E->arr].name); if (E->at < NOUT) P("            out_en_r[%d] <= 1'b1;\n", E->at); }
                    P("        end\n");
                    if (sync) {
                        // a registered memory gives the word a clock after its address
                        P("        b_vld <= b_act;\n        if (b_vld) begin\n            out_r <= %s_rd;\n", arrs[E->arr].name);
                        if (E->at < NOUT) P("            out_en_r[%d] <= 1'b1;\n", E->at);
                        P("        end\n        if (~b_act & ~b_vld) begin\n");
                    } else P("        if (~b_act) begin\n");
                    waits = 1;
                }
                // a burst toma (burst.md section 11): each word offered by
                // flipping T, with the last-word bit, and taken when the
                // partner's C follows; on a _sync link, after the first, the
                // rest a word a clock with the valid bit
                if (E->k == E_TMB && E->wstep == s) {
                    int k = E->at, sync = !arrs[E->arr].async, ls = BIT(LSYNC, k);
                    const char *rd = arrs[E->arr].name;
                    P("        if (~b_hs) begin\n            if (b_wt) begin\n                if (pc%d == rT%d) begin\n", k, k);
                    P("                    b_wt <= 1'b0;\n                    b_cnt <= b_cnt - %d'd1;\n                    b_ptr <= b_ptr + %d'd1;\n                    b_rdy <= 1'b0;\n", NU, NU);
                    if (ls) P("                    if (b_cnt != %d'd1) b_hs <= 1'b1;\n", NU);
                    P("                end\n            end else if (b_act) begin\n");
                    if (sync) P("                if (~b_rdy) b_rdy <= 1'b1; else begin\n");
                    else      P("                begin\n");
                    P("                    toma_dado_r <= %s_rd;\n                    toma_fim_r <= (b_cnt == %d'd1);\n                    rT%d <= ~rT%d;\n                    b_wt <= 1'b1;\n                end\n", rd, NU, k, k);
                    P("            end\n        end else begin\n");
                    if (sync) {
                        P("            b_vld <= b_act;\n            b_lst <= (b_cnt == %d'd1);\n", NU);
                        P("            if (b_act) begin\n                b_ptr <= b_ptr + %d'd1;\n                b_cnt <= b_cnt - %d'd1;\n            end\n", NU, NU);
                        P("            if (b_vld) begin\n                toma_dado_r <= %s_rd;\n                toma_vld_r <= 1'b1;\n                toma_fim_r <= b_lst;\n            end\n", rd);
                    } else {
                        P("            if (b_act) begin\n                toma_dado_r <= %s_rd;\n                toma_vld_r <= 1'b1;\n                toma_fim_r <= (b_cnt == %d'd1);\n", rd, NU);
                        P("                b_ptr <= b_ptr + %d'd1;\n                b_cnt <= b_cnt - %d'd1;\n            end\n", NU, NU);
                    }
                    P("        end\n        if (~b_wt & ~b_act%s) begin\n", sync ? " & ~b_vld" : "");
                    waits = 1;
                }
                // a burst cade: a word taken goes to the pointer; it stops
                // at its count or at the partner's last word
                if (E->k == E_CDB && E->wstep == s) {
                    int k = E->at, ls = BIT(LSYNC, k);
                    P("        if (bt%d) begin\n            b_ptr <= b_ptr + %d'd1;\n            b_cnt <= b_cnt - %d'd1;\n            b_word <= cade_dado_%d;\n", e, NU, NU, k);
                    P("            if (pt%d != rC%d) begin\n                rC%d <= ~rC%d;\n", k, k, k, k);
                    if (ls) P("                b_hs <= 1'b1;\n");
                    P("            end\n            if (cade_fim_%d | (b_cnt == %d'd1)) b_stop <= 1'b1;\n        end\n", k, NU);
                    P("        if (b_stop | ~b_act");
                    if (ls) P(" | (b_hs & cade_fim_%d & ~cade_vld_%d)", k, k);
                    P(") begin\n");
                    waits = 1;
                }
            }
            for (n = B->n0; n < B->n1; n++)
                if (nodes[n].temp && nodes[n].step == s) P("        t%d <= n%d;\n", nodes[n].treg, n);
            for (e = B->e0; e < B->e1; e++) {
                Eff *E = &effs[e];
                if (E->step != s) continue;
                if (E->k == E_VARW && E->live) {
                    int w = v_bits[E->at];
                    if (w <= 0 || w >= NU) P("        v%d <= %s;\n", E->at, ref(E->val, s));
                    else if (nodes[E->val].k == K_CONST) P("        r%d <= %d'h%llx;\n", E->at, w, (unsigned long long)(nodes[E->val].val & ((1ull << w) - 1)));
                    else P("        r%d <= %s[%d:0];\n", E->at, ref(E->val, s), w - 1);
                }
                if (E->k == E_OUT) {
                    P("        out_r <= %s;\n", ref(E->val, s));
                    if (NOUT > 0 && E->at < NOUT) P("        out_en_r[%d] <= 1'b1;\n", E->at);
                }
                if (E->k == E_TOM) {
                    P("        toma_dado_r <= %s;\n        rT%d <= ~rT%d;\n", ref(E->val, s), E->at, E->at);
                    if (PIN_TMB) P("        toma_fim_r <= 1'b0;\n");
                }
                if (E->k >= E_BOT) {
                    P("        b_ptr <= %s;\n        b_cnt <= %s;\n        b_vld <= 1'b0;\n", ref(E->idx, s), ref(E->val, s));
                    if (E->k == E_BIN || E->k == E_CDB) P("        b_word <= %s;\n", lit(nodes[E->aux].val));
                    if (E->k == E_TMB || E->k == E_CDB) P("        b_wt <= 1'b0;\n        b_hs <= 1'b0;\n        b_rdy <= 1'b0;\n        b_stop <= 1'b0;\n");
                }
            }
            if (!last) { P("        st <= %d'd%d;\n%s    end\n", STW, state_of(b, s + 1), waits ? "        end\n" : ""); continue; }
            if (has_acc && B->live_out && B->accout >= 0 && B->accout != B->accin) P("        acc <= %s;\n", ref(B->accout, s));
            if (B->npush || B->npop) {
                for (i = 0; i < B->npush; i++) {
                    int d = i - B->npop;
                    if (d < 0) P("        stk[sp - %d'd%d] <= %s;\n", SPW, -d, ref(B->push[i], s));
                    else       P("        stk[sp + %d'd%d] <= %s;\n", SPW, d, ref(B->push[i], s));
                }
                if (B->npush > B->npop)      P("        sp <= sp + %d'd%d;\n", SPW, B->npush - B->npop);
                else if (B->npush < B->npop) P("        sp <= sp - %d'd%d;\n", SPW, B->npop - B->npush);
            }
            switch (B->term) {
            case T_FALL: P("        st <= %d'd%d;\n", STW, state_of(thread_of(B->next), 0)); break;
            case T_JMP:  P("        st <= %d'd%d;\n", STW, state_of(thread_of(B->target), 0)); break;
            case T_COND: {
                int tz = state_of(thread_of(B->target), 0), tn = state_of(thread_of(B->next), 0);
                P("        st <= (%s == %s) ? %d'd%d : %d'd%d;\n", ref(B->cond, s), lit(0), STW, B->condz ? tz : tn, STW, B->condz ? tn : tz);
                break;
            }
            case T_CALL:
                if (SDEPTH > 1) P("        rstk[rsp] <= %d'd%d;\n        rsp <= rsp + %d'd1;\n", STW, state_of(thread_of(B->next), 0), RPW);
                else            P("        ret0 <= %d'd%d;\n", STW, state_of(thread_of(B->next), 0));
                P("        st <= %d'd%d;\n", STW, state_of(thread_of(B->target), 0));
                break;
            case T_RET:
                if (SDEPTH > 1) P("        st <= rstk[rsp - %d'd1];\n        rsp <= rsp - %d'd1;\n", RPW, RPW);
                else            P("        st <= ret0;\n");
                break;
            }
            if (waits) P("        end\n");
            P("    end\n");
        }
    }
    P("    default: st <= %d'd%d;\n", STW, state_of(0, 0));
    P("    endcase\nend\n\nendmodule\n");
    if (has_ula) copy_ula();
    if (CKSTEP > 1) copy_step();
    free(st);
}

// the testbench: the files of the processor's own (input_N.txt, output_N.txt)
static void emit_tb(const char *path)
{
    FILE *f = fopen(path, "w");
    int i, halt = -1, b;
    if (!f) fatal(MSG_LEAN_ERR_WRITE, path);
    // the state of a block that jumps to itself and does nothing else
    for (b = 0; b < nblk; b++)
        if (blks[b].reach && blks[b].term == T_JMP && thread_of(blks[b].target) == b && blks[b].nsteps == 1 && blks[b].e0 == blks[b].e1) halt = state_of(b, 0);
    fprintf(f, "// %s_%s_tb.v -- runs %s_%s on the files the processor's testbench uses:\n", prname, SUF, prname, SUF);
    fprintf(f, "// input_N.txt in, output_N.txt out, in the folder it runs in. +cycles=<n>\n// sets how many clocks (default 10000). Written by leancomp (#266).\n\n");
    fprintf(f, "`timescale 1ns/1ps\n\nmodule %s_%s_tb();\n\nreg clk = 0, rst = 1;\nalways #5 clk = ~clk;\n\n", prname, SUF);
    fprintf(f, "reg  signed [%d:0] io_in = 0;\nwire signed [%d:0] io_out;\n", NU - 1, NU - 1);
    if (NIN > 0)  fprintf(f, "wire [%d:0] req_in;\n", NIN - 1);
    if (NOUT > 0) fprintf(f, "wire [%d:0] out_en;\n", NOUT - 1);
    // the links' partners, as the instruction-set simulator has them with -d:
    // a TOM link's takes each word as soon as it sees it and writes it to
    // toma_k.txt; a CAD link's offers the next number of cade_k.txt as soon as
    // the last one was taken
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) fprintf(f, "wire toma_%d;\nreg  valeu_%d = 0;\ninteger ftom_%d;\n", i, i, i);
        if (BIT(CADS, i)) fprintf(f, "wire cade_%d;\nreg  taqui_%d = 0;\nreg signed [%d:0] cade_dado_%d = 0;\nreg signed [%d:0] cw_%d = 0;\ninteger fcad_%d;\nreg cad_end_%d = 0;\n", i, i, NU - 1, i, NU - 1, i, i, i);
    }
    if (TOMS) fprintf(f, "wire signed [%d:0] toma_dado;\n", NU - 1);
    if (PIN_TMB) fprintf(f, "wire toma_vld;\ninteger toma_lnk = 0;\n");
    fprintf(f, "\n%s_%s dut (.clk(clk), .rst(rst)%s, .out_sig(io_out)%s%s", prname, SUF,
            NIN > 0 ? ", .in_sig(io_in)" : "", NIN > 0 ? ", .req_in(req_in)" : "", NOUT > 0 ? ", .out_en(out_en)" : "");
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) fprintf(f, ", .toma_%d(toma_%d), .valeu_%d(valeu_%d)", i, i, i, i);
        if (BIT(CADS, i)) fprintf(f, ", .cade_%d(cade_%d), .taqui_%d(taqui_%d), .cade_dado_%d(cade_dado_%d)", i, i, i, i, i, i);
    }
    if (TOMS) fprintf(f, ", .toma_dado(toma_dado)");
    if (ITRADD > 0) fprintf(f, ", .itr(1'b0)");      // --single only: the circuit refuses #PRACA
    // the link bursts' bits: a word of the stream comes with toma_vld, on the
    // link whose T flipped last; the partner that offers words sends one at a time
    if (PIN_TMB) fprintf(f, ", .toma_vld(toma_vld), .toma_fim()");
    if (PIN_CDB) for (i = 0; i < 64; i++) if (BIT(CADS, i)) fprintf(f, ", .cade_vld_%d(1'b0), .cade_fim_%d(1'b0)", i, i);
    fprintf(f, ");\n\n");
    fprintf(f, "integer cycles, cyc = 0, halted = 0, r;\n");
    for (i = 0; i < NIN; i++)  fprintf(f, "integer fin_%d;\nreg signed [%d:0] in_%d = 0;\n", i, NU - 1, i);
    for (i = 0; i < NOUT; i++) fprintf(f, "integer fout_%d;\n", i);
    fprintf(f, "\ninitial begin\n    if (!$value$plusargs(\"cycles=%%d\", cycles)) cycles = 10000;\n");
    for (i = 0; i < NIN; i++)  fprintf(f, "    fin_%d = $fopen(\"input_%d.txt\", \"r\");\n", i, i);
    for (i = 0; i < NOUT; i++) fprintf(f, "    fout_%d = $fopen(\"output_%d.txt\", \"w\");\n", i, i);
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) fprintf(f, "    ftom_%d = $fopen(\"toma_%d.txt\", \"w\");\n", i, i);
        if (BIT(CADS, i)) fprintf(f, "    fcad_%d = $fopen(\"cade_%d.txt\", \"r\");\n", i, i);
    }
    // between two edges: a circuit that reads a port in its first step asks for
    // the word at the falling edge at 10, and rst changing at that same time lost it
    fprintf(f, "    #7 rst = 0;\nend\n\n");
    if (TOMS || CADS) {
        fprintf(f, "always @(posedge clk) if (!rst) begin\n");
        for (i = 0; i < 64; i++) {
            if (BIT(TOMS, i)) fprintf(f, "    if (toma_%d != valeu_%d) begin $fdisplay(ftom_%d, \"%%0d\", toma_dado); valeu_%d <= toma_%d;", i, i, i, i, i);
            if (BIT(TOMS, i) && PIN_TMB) fprintf(f, " toma_lnk <= %d;", i);
            if (BIT(TOMS, i)) fprintf(f, " end\n");
            if (BIT(TOMS, i) && PIN_TMB) fprintf(f, "    if (toma_vld && toma_lnk == %d) $fdisplay(ftom_%d, \"%%0d\", toma_dado);\n", i, i);
            if (BIT(CADS, i)) fprintf(f, "    if (cade_%d == taqui_%d && fcad_%d != 0 && !cad_end_%d) begin\n        r = $fscanf(fcad_%d, \"%%d\", cw_%d);\n        if (r == 1) begin cade_dado_%d <= cw_%d; taqui_%d <= ~taqui_%d; end else cad_end_%d <= 1;\n    end\n", i, i, i, i, i, i, i, i, i, i, i);
        }
        fprintf(f, "end\n\n");
    }
    if (NIN > 0) {
        fprintf(f, "always @(*) begin\n    io_in = 0;\n");
        for (i = 0; i < NIN; i++) fprintf(f, "    if (req_in[%d]) io_in = in_%d;\n", i, i);
        fprintf(f, "end\n\nalways @(negedge clk) begin\n");
        for (i = 0; i < NIN; i++) fprintf(f, "    if (fin_%d != 0 && req_in[%d]) r = $fscanf(fin_%d, \"%%d\", in_%d);\n", i, i, i, i);
        fprintf(f, "end\n\n");
    }
    fprintf(f, "always @(posedge clk) begin\n");
    for (i = 0; i < NOUT; i++) fprintf(f, "    if (out_en[%d]) $fdisplay(fout_%d, \"%%0d\", io_out);\n", i, i);
    fprintf(f, "    cyc <= cyc + 1;\n");
    if (halt >= 0 && CKSTEP > 1) fprintf(f, "    if (dut.p_%s_lean.core.st == %d) halted <= halted + 1; else halted <= 0;\n", prname, halt);
    else if (halt >= 0) fprintf(f, "    if (dut.st == %d) halted <= halted + 1; else halted <= 0;\n", halt);
    fprintf(f, "    if (cyc >= cycles || halted >= %d) begin\n        $display(\"lean: %%0d cycles%%s\", cyc, halted >= %d ? \", halted\" : \"\");\n        $finish;\n    end\nend\n\nendmodule\n", 4 * CKSTEP, 4 * CKSTEP);
    if (fclose(f) != 0) fatal(MSG_LEAN_ERR_WRITE, path);
}

// ----------------------------------------------------------------------------
// the processor or the circuit: the numbers to choose by ------------------------------
// ----------------------------------------------------------------------------
// The dedicated circuit is not always the better one: a short program whose
// time goes in a loop comes out smaller and faster than its processor, a long
// one faster and larger (docs/design/lean-circuit.md). So leancomp ends by
// putting the two side by side: what each is made of, how many clocks the
// circuit is likely to save, and, with Yosys on the PATH, the logic each takes,
// synthesized there and then. The verdict is a reading of those numbers.

static int MEASURE = 1;                 // --no-measure: no Yosys run

#ifdef _WIN32
#define NULLDEV "NUL"
#else
#define NULLDEV "/dev/null"
#endif

// The cells of the last statistics block of a Yosys log: the ALUTs, the
// flip-flops, the memory blocks and the multipliers of synth_intel_alm.
// Yosys 0.56 prints "<cell> <count>", 0.66 "<count> <cell>".
static int ys_cells(const char *path, long *alut, long *ff, long *ram, long *dsp)
{
    char *t = slurp(path, 0), *p, *q;
    if (!t) return 0;
    for (p = t, q = NULL; (p = strstr(p, "Printing statistics")) != NULL; p++) q = p;
    *alut = *ff = *ram = *dsp = 0;
    if (!q) { free(t); return 0; }
    for (p = q; *p; ) {
        char a[128], b[128];
        const char *cell;
        long n;
        if (sscanf(p, " %127s %127s", a, b) == 2) {
            if (a[0] >= '0' && a[0] <= '9') { n = atol(a); cell = b; } else { n = atol(b); cell = a; }
            if      (!strncmp(cell, "MISTRAL_ALUT", 12)) *alut += n;
            else if (!strcmp(cell, "MISTRAL_FF"))       *ff += n;
            else if (!strncmp(cell, "MISTRAL_M", 9) && (strstr(cell, "10K") || strstr(cell, "LAB"))) *ram += n;
            else if (!strncmp(cell, "MISTRAL_MUL", 11)) *dsp += n;
        }
        while (*p && *p != '\n') p++;
        if (*p) p++;
    }
    free(t);
    return *alut > 0 || *ff > 0;
}

// synthesizes `top` from `files` with Yosys, for Cyclone V cells; 1 and the counts when it worked
static int ys_run(const char *tag, const char *files, const char *blackbox, const char *top, long *alut, long *ff, long *ram, long *dsp)
{
    char ys[4096], log[4096], cmd[9000];
    FILE *f;
    int ok;
    snprintf(ys, sizeof ys, "%s/%s_area_%s.ys", prdir, prname, tag);
    snprintf(log, sizeof log, "%s/%s_area_%s.log", prdir, prname, tag);
    if (!(f = fopen(ys, "w"))) return 0;
    fprintf(f, "read_verilog -sv %s\n", files);
    if (blackbox) fprintf(f, "blackbox %s\n", blackbox);
    fprintf(f, "synth_intel_alm -family cyclonev -top %s\nstat\n", top);
    fclose(f);
    remove(log);
    snprintf(cmd, sizeof cmd, "yosys -q -l \"%s\" \"%s\" > " NULLDEV " 2>&1", log, ys);
    ok = system(cmd) == 0 && ys_cells(log, alut, ff, ram, dsp);
    remove(ys);
    if (ok) remove(log);                // a run that failed keeps its log
    return ok;
}

static void report(void)
{
    int *depth = zalloc(((size_t)nblk + 1) * sizeof *depth);
    int b, u, n, e, ops = 0, waits = 0, regbits, measured = 0;
    double wi = 0, ws = 0, speed, area = 0;
    long pa = 0, pf = 0, pr = 0, pd = 0, ca = 0, cf = 0, cr = 0, cd = 0;

    // The clocks: the processor takes one an instruction, the circuit one a
    // step. Nobody knows here how many turns a loop takes, so a block counts
    // 10 times for each loop it is inside (a jump back to a block before it).
    for (u = 0; u < nblk; u++) {
        Blk *B = &blks[u];
        int t[2], k;
        t[0] = (B->term == T_FALL || B->term == T_RET) ? -1 : B->target;
        t[1] = (B->term == T_COND) ? B->next : -1;
        for (k = 0; k < 2; k++) if (t[k] >= 0 && t[k] <= u) for (b = t[k]; b <= u; b++) if (depth[b] < 6) depth[b]++;
    }
    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        double w = 1;
        int k, turns = 1;
        for (k = 0; k < depth[b]; k++) w *= 10;
        if (rot_arr[b] >= 0) turns = arrs[rot_arr[b]].size - 1;     // the loop that shifted an array ran that many times
        wi += w * turns * (B->last - B->first + 1);
        if (B->reach) ws += w * B->nsteps;
        if (!B->reach) continue;
        for (n = B->n0; n < B->n1; n++) if (nodes[n].need && (nodes[n].k == K_OP1 || nodes[n].k == K_OP2) && nodes[n].op != O_FFTREV) ops++;
        if (depth[b] > 0) for (e = B->e0; e < B->e1; e++) if (effs[e].k == E_IN || effs[e].k == E_CAD || effs[e].k == E_TOM || effs[e].k >= E_BOT) waits = 1;
    }
    speed = ws > 0 ? wi / ws : 1;
    regbits = n_vars + n_temps * NU + (has_stk ? DDEPTH * NU : 0) + (has_ret ? SDEPTH * STW : 0) + (has_burst ? 3 * NU : 0);

    printf(MSG_LEAN_CMP_HEAD, prname);
    printf(MSG_LEAN_CMP_PROG, MINSTS, n_states);
    printf(MSG_LEAN_CMP_DATA, MDATAS, regbits, n_arr_used, n_arr_bits);
    printf(MSG_LEAN_CMP_ARITH, ops);
    printf(MSG_LEAN_CMP_CLOCKS, CKSTEP, speed);

    // the logic, synthesized by Yosys when it is there
    if (MEASURE && system("yosys -V > " NULLDEV " 2>&1") == 0) {
        static const char *const cand[] = EXE_HDL_DIRS;
        char *dir = exe_find_dir(cand), files[8192];
        fflush(stdout);
        if (dir) {
            snprintf(files, sizeof files, "\"%s/%s.v\" \"%s/processor.v\" \"%s/core.v\" \"%s/ula.v\" \"%s/addr_dec.v\" \"%s/instr_dec.v\"",
                     prdir, prname, dir, dir, dir, dir, dir);
            measured = ys_run("sapho", files, "mem_instr mem_data", prname, &pa, &pf, &pr, &pd);
            if (measured) {
                char top[1100];
                snprintf(files, sizeof files, "\"%s/%s_lean.v\"", prdir, prname);
                snprintf(top, sizeof top, "%s_lean", prname);
                measured = ys_run("lean", files, NULL, top, &ca, &cf, &cr, &cd);
            }
            free(dir);
        }
        if (measured) {
            area = pa > 0 ? (double)ca / (double)pa : 0;
            printf(MSG_LEAN_CMP_LOGIC, pa, pf, ca, cf, area);
            printf(MSG_LEAN_CMP_BLOCKS, pr + 2, pd, cr, cd);      // the processor's two memories were left out of the synthesis
        } else printf(MSG_LEAN_CMP_NOLOGIC_FAIL);
    } else if (MEASURE) printf(MSG_LEAN_CMP_NOLOGIC);

    // the verdict
    if (measured) {
        if (area <= 1.1 && speed >= 1.5)      printf(MSG_LEAN_VERDICT_YES, speed);
        else if (area <= 1.1)                 printf(MSG_LEAN_VERDICT_SAME, area, speed);
        else if (speed >= area)               printf(MSG_LEAN_VERDICT_TRADE, area, speed);
        else                                  printf(MSG_LEAN_VERDICT_NO, area, speed);
    } else {
        // no synthesis: a guess from what the circuit is made of
        if (n_states <= 32 && ops <= 24)      printf(MSG_LEAN_GUESS_YES, speed);
        else                                  printf(MSG_LEAN_GUESS_NO, speed);
    }
    if (waits) printf(MSG_LEAN_CMP_WAITS);
    printf(MSG_LEAN_CMP_FOOT);
    free(depth);
}

// ----------------------------------------------------------------------------
// main -----------------------------------------------------------------------------
// ----------------------------------------------------------------------------

int main(int argc, char **argv)
{
    const char *vfile = NULL, *sarif = NULL;
    char path[4096], *t, *p;
    long v;
    int i, b, n, ni, nd, single = 0;

    console_utf8();
    lang_en = yanc_lang(&argc, argv, "leancomp");

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) { printf(MSG_LEAN_HELP, YANC_VERSION); return 0; }
        else if (!strcmp(argv[i], "-V") || !strcmp(argv[i], "--version")) { printf("leancomp %s\n", YANC_VERSION); return 0; }
        else if (!strcmp(argv[i], "--chain") && i + 1 < argc) CHAIN = atof(argv[++i]);
        else if (!strcmp(argv[i], "--async") && i + 1 < argc) ASYNC_MAX = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--no-rotate")) ROTATE = 0;
        else if (!strcmp(argv[i], "--no-narrow")) NARROW = 0;
        else if (!strcmp(argv[i], "--no-measure")) MEASURE = 0;
        else if (!strcmp(argv[i], "--single")) single = 1;
        else if (!strcmp(argv[i], "--sarif") && i + 1 < argc) sarif = argv[++i];
        else if (argv[i][0] == '-' || vfile) { fprintf(stderr, MSG_LEAN_ERR_ARG, argv[i]); fprintf(stderr, MSG_LEAN_HELP, YANC_VERSION); return EXIT_FAILURE; }
        else vfile = argv[i];
    }
    if (!vfile) { fprintf(stderr, MSG_LEAN_HELP, YANC_VERSION); return EXIT_FAILURE; }
    if (sarif) sarif_open(sarif, vfile, "leancomp", YANC_VERSION);
    if (CHAIN != 0 && CHAIN < 1.0) CHAIN = 1.0;

    // <folder>/<name>.v
    n = (int)strlen(vfile);
    if (n < 3 || strcmp(vfile + n - 2, ".v")) fatal(MSG_LEAN_ERR_NOT_V, vfile);
    prdir = zalloc((size_t)n + 2); strcpy(prdir, vfile);
    for (p = prdir; *p; p++) if (*p == '\\') *p = '/';
    p = strrchr(prdir, '/');
    if (p) { *p = 0; prname = p + 1; } else { prname = zalloc((size_t)n + 1); strcpy(prname, prdir); strcpy(prdir, "."); }
    prname[strlen(prname) - 2] = 0;

    // the processor
    t = slurp(vfile, 1);
    if (vparam(t, "NUBITS", &v)) NU = (int)v;
    if (vparam(t, "NBOPER", &v)) NBOPER = (int)v;
    if (vparam(t, "NUGAIN", &v)) NUGAIN = v;
    if (vparam(t, "SDEPTH", &v)) SDEPTH = (int)v;
    if (vparam(t, "DDEPTH", &v)) DDEPTH = (int)v;
    if (vparam(t, "FFTSIZ", &v)) FFTSIZ = (int)v;
    if (vparam(t, "PIPELN", &v)) PIPELN = (int)v;
    if (vparam(t, "CKSTEP", &v)) CKSTEP = (int)v;
    if (vparam(t, "ITRADD", &v)) ITRADD = (int)v;
    if (vparam(t, "NLINK",  &v)) NLINK = (int)v;
    TOMS = vbits(t, "TOMS"); CADS = vbits(t, "CADS"); LSYNC = vbits(t, "LSYNC");
    if (vparam(t, "NBMANT", &v)) NBMANT = (int)v;
    if (vparam(t, "NBEXPO", &v)) NBEXPO = (int)v;
    if (vparam(t, "FROUND", &v)) FROUND = (int)v;
    NIN = vport(t, "req_in"); NOUT = vport(t, "out_en");
    {
        const char *end = strstr(t, ");"), *q;
        PIN_TMB = (q = strstr(t, "output toma_vld")) != NULL && end && q < end;
        PIN_CDB = (q = strstr(t, "cade_vld_")) != NULL && end && q < end;
    }
    free(t);
    MASK = (NU >= 64) ? ~0ull : (1ull << NU) - 1;
    if (SDEPTH < 1) SDEPTH = 1;
    if (DDEPTH < 1) DDEPTH = 1;

    // --single: the processor itself, in one file
    if (single) {
        SUF = "single";
        snprintf(path, sizeof path, "%s/%s_inst.mif", prdir, prname); imem = read_mif(path, &ni);
        snprintf(path, sizeof path, "%s/%s_data.mif", prdir, prname); dmem = read_mif(path, &nd);
        MINSTS = ni; MDATAS = nd;
        snprintf(path, sizeof path, "%s/%s_single.v", prdir, prname);
        fo = fopen(path, "w");
        if (!fo) fatal(MSG_LEAN_ERR_WRITE, path);
        emit_single();
        if (fclose(fo) != 0) fatal(MSG_LEAN_ERR_WRITE, path);
        snprintf(path, sizeof path, "%s/%s_single_tb.v", prdir, prname);
        emit_tb(path);
        printf(MSG_SINGLE_DONE, prname, MINSTS, MDATAS, prname);
        sarif_done();
        return 0;
    }

    snprintf(path, sizeof path, "%s/%s.v", prdir, prname);
    if (ITRADD > 0) fatal(MSG_LEAN_ERR_FEATURE, MSG_LEAN_WORD_ITR, path);
    if (PIPELN != 0) fatal(MSG_LEAN_ERR_FEATURE, MSG_LEAN_WORD_PIPELN, path);

    snprintf(path, sizeof path, "%s/%s_inst.mif", prdir, prname); imem = read_mif(path, &ni);
    snprintf(path, sizeof path, "%s/%s_data.mif", prdir, prname); dmem = read_mif(path, &nd);
    MINSTS = ni; MDATAS = nd;
    snprintf(path, sizeof path, "%s/data_map.txt", prdir); read_map(path);
    for (i = 0; i < narr; i++) arrs[i].async = arrs[i].size <= ASYNC_MAX;

    make_blocks();
    scan_data();
    cur_val = zalloc(((size_t)MDATAS + (size_t)narr + 2) * sizeof *cur_val);
    cur_stamp = zalloc(((size_t)MDATAS + (size_t)narr + 2) * sizeof *cur_stamp);
    for (i = 0; i < MDATAS + narr + 2; i++) cur_stamp[i] = -1;
    arr_ver = zalloc(((size_t)narr + 1) * sizeof *arr_ver);
    arr_vstamp = zalloc(((size_t)narr + 1) * sizeof *arr_vstamp);
    arr_lastw = zalloc(((size_t)narr + 1) * sizeof *arr_lastw);
    sch_lastw = zalloc(((size_t)narr + 1) * sizeof *sch_lastw);
    sch_maxr = zalloc(((size_t)narr + 1) * sizeof *sch_maxr);
    sch_stamp = zalloc(((size_t)narr + 1) * sizeof *sch_stamp);
    for (i = 0; i <= narr; i++) { arr_vstamp[i] = -1; sch_stamp[i] = -1; }

    for (b = 0; b < nblk; b++) run_block(b);
    analyse();
    // the arrays the program only shifts become circular buffers: the blocks
    // are run again, every access to such an array through its base
    find_rot();
    if (n_rot > 0) {
        nnode = 0; neff = 0;
        for (i = 0; i < MDATAS + narr + 2; i++) cur_stamp[i] = -1;
        for (i = 0; i <= narr; i++) arr_vstamp[i] = -1;
        for (i = 0; i < narr; i++) if (rot_dir[i]) { v_written[base_var(i)] = 1; v_read[base_var(i)] = 1; }
        for (b = 0; b < nblk; b++) { free(blks[b].push); blks[b].push = NULL; run_block(b); }
        analyse();
    }
    find_bits();
    n_states = 0;
    // The states share one arithmetic unit, and a synthesis tool times the path
    // from the operands of one through the operation of another to the jump of a
    // third. With #CKSTEP every path has the same clocks, so each operation of
    // the unit is given the time of the slowest.
    if (CHAIN == 0) CHAIN = (CKSTEP > 1) ? 5.0 : 6.0;
    if (CKSTEP > 1)
        for (i = 0; i < nnode; i++)
            if (nodes[i].need && ula_code(nodes[i].op, NULL, NULL) && op_cost(nodes[i].op) > unit_cost) unit_cost = op_cost(nodes[i].op);
    for (b = 0; b < nblk; b++) {
        if (!blks[b].reach) continue;
        schedule(b);
        blks[b].s0 = n_states;
        n_states += blks[b].nsteps;
    }
    STW = clog2(n_states) ? clog2(n_states) : 1;

    snprintf(path, sizeof path, "%s/%s_lean.v", prdir, prname);
    dry = 1; emit();                 // finds the values that cross a step
    share_temps();
    fo = fopen(path, "w");
    if (!fo) fatal(MSG_LEAN_ERR_WRITE, path);
    dry = 0; emit();
    if (fclose(fo) != 0) fatal(MSG_LEAN_ERR_WRITE, path);
    snprintf(path, sizeof path, "%s/%s_lean_tb.v", prdir, prname);
    emit_tb(path);

    printf(MSG_LEAN_DONE, prname, n_states, MINSTS, n_vars, n_temps * NU, n_arr_used, n_arr_bits,
           has_mul ? MSG_LEAN_WORD_YES : MSG_LEAN_WORD_NO);
    if (n_rot > 0) printf(MSG_LEAN_ROT, n_rot);
    report();
    sarif_done();
    return 0;
}
