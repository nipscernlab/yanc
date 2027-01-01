// ----------------------------------------------------------------------------
// the instruction set (the numbers of Compilers/common/isa.tsv) ---------------
// ----------------------------------------------------------------------------

#include "../Headers/isa.h"

#include "../Headers/processor.h"
#include "../Headers/util.h"

const char *const MNE[NOPCODES] = {
    "NOP",     "LOD",      "P_LOD",   "LDI",      "ILI",     "SET",     "SET_P",    "STI",
    "ISI",     "PSH",      "POP",     "INN",      "F_INN",   "P_INN",   "PF_INN",   "OUT",
    "JMP",     "JIZ",      "JNZ",     "CAL",      "RET",     "TOM",     "CAD",      "ADD",
    "S_ADD",   "MLT",      "S_MLT",   "DIV",      "S_DIV",   "MOD",     "S_MOD",    "SGN",
    "S_SGN",   "F_ADD",    "SF_ADD",  "F_SU1",    "F_SU2",   "SF_SU1",  "SF_SU2",   "F_MLT",
    "SF_MLT",  "F_DIV",    "SF_DIV",  "F_SGN",    "SF_SGN",  "F_SCL",   "SF_SCL",   "NEG",
    "NEG_M",   "P_NEG_M",  "ABS",     "ABS_M",    "P_ABS_M", "PST",     "PST_M",    "P_PST_M",
    "NRM",     "NRM_M",    "P_NRM_M", "INV",      "INV_M",   "P_INV_M", "LIN",      "LIN_M",
    "P_LIN_M", "F_NEG",    "F_NEG_M", "PF_NEG_M", "F_ABS",   "F_ABS_M", "PF_ABS_M", "F_PST",
    "F_PST_M", "PF_PST_M", "F_ROT",   "XPO",      "XPO_M",   "I2F",     "I2F_M",    "P_I2F_M",
    "F2I",     "F2I_M",    "P_F2I_M", "AND",      "S_AND",   "ORR",     "S_ORR",    "XOR",
    "S_XOR",   "LAN",      "S_LAN",   "LOR",      "S_LOR",   "LES",     "S_LES",    "GRE",
    "S_GRE",   "EQU",      "S_EQU",   "F_LES",    "SF_LES",  "F_GRE",   "SF_GRE",   "SHL",
    "S_SHL",   "SHR",      "S_SHR",   "SRS",      "S_SRS",   "INC",     "P_INC",    "QUO",
    "REM",     "F_QUO",    "MLH",     "S_MLH",    "BOT",     "BIN",     "TMB",      "CDB"};

// the form of a one- or two-operand instruction, and its operation
int op_form(int op, int *base) {
    switch (op) {
    case ADD:
    case MLT:
    case SGN:
    case AND:
    case ORR:
    case XOR:
    case LAN:
    case LOR:
    case LES:
    case GRE:
    case EQU:
    case SHL:
    case SHR:
    case SRS:
    case MLH:
        *base = op;
        return F_BIN_M;
    case S_ADD:
    case S_MLT:
    case S_SGN:
    case S_AND:
    case S_ORR:
    case S_XOR:
    case S_LAN:
    case S_LOR:
    case S_LES:
    case S_GRE:
    case S_EQU:
    case S_SHL:
    case S_SHR:
    case S_SRS:
    case S_MLH:
        *base = op - 1;
        return F_BIN_S;
    case NEG:
    case ABS:
    case PST:
    case NRM:
    case INV:
    case LIN:
        *base = op;
        return F_UN_A;
    case NEG_M:
    case ABS_M:
    case PST_M:
    case NRM_M:
    case INV_M:
    case LIN_M:
        *base = op - 1;
        return F_UN_M;
    case P_NEG_M:
    case P_ABS_M:
    case P_PST_M:
    case P_NRM_M:
    case P_INV_M:
    case P_LIN_M:
        *base = op - 2;
        return F_UN_PM;
    // float
    case F_ADD:
    case F_SU1:
    case F_SU2:
    case F_MLT:
    case F_SGN:
    case F_SCL:
    case F_LES:
    case F_GRE:
        *base = op;
        return F_BIN_M;
    case SF_ADD:
    case SF_MLT:
    case SF_SGN:
    case SF_SCL:
    case SF_LES:
    case SF_GRE:
        *base = op - 1;
        return F_BIN_S;
    case SF_SU1:
    case SF_SU2:
        *base = op - 2;
        return F_BIN_S;
    case F_NEG:
    case F_ABS:
    case F_PST:
    case F_ROT:
    case XPO:
    case I2F:
    case F2I:
        *base = op;
        return F_UN_A;
    case F_NEG_M:
    case F_ABS_M:
    case F_PST_M:
    case XPO_M:
    case I2F_M:
    case F2I_M:
        *base = op - 1;
        return F_UN_M;
    case PF_NEG_M:
    case PF_ABS_M:
    case PF_PST_M:
    case P_I2F_M:
    case P_F2I_M:
        *base = op - 2;
        return F_UN_PM;
    }
    return F_NONE;
}

// An operation the circuit leaves to SAPHO's own arithmetic unit (ula.sv,
// copied into the file): the float ones and the divisions, so that every
// result is the processor's bit for bit. Returns the unit's operation
// number (instr_dec.sv), 0 for an operation written here; *start gets the
// number a division gives the unit when it starts, *lat the steps from
// there to its result.
int HAS_IDIV;

int ula_code(int op, int *start, int *lat) {
    int st = 0, la = 0, c = 0;
    switch (op) {
    case F_ADD:
        c = 3;
        break;
    case F_SU1:
        c = 47;
        break;
    case F_SU2:
        c = 48;
        break;
    case F_MLT:
        c = 5;
        break;
    case F_SGN:
        c = 10;
        break;
    case F_SCL:
        c = 49;
        break;
    case F_LES:
        c = 39;
        break;
    case F_GRE:
        c = 41;
        break;
    case F_NEG:
        c = 13;
        break;
    case F_ABS:
        c = 17;
        break;
    case F_PST:
        c = 21;
        break;
    case F_ROT:
        c = 46;
        break;
    case XPO:
        c = 50;
        break;
    case I2F:
        c = 25;
        break;
    case F2I:
        c = 27;
        break;
    // ula.sv: IDIV_STG 5; F_DIV 4, or 5 when it shares the integer divider
    case O_QUO:
        c = 6;
        st = 0;
        la = 4;
        break;
    case O_REM:
        c = 8;
        st = 0;
        la = 4;
        break;
    case O_FQUO:
        c = 7;
        st = 52;
        la = HAS_IDIV ? 4 : 3;
        break;
    }
    if (start) {
        *start = st;
    }
    if (lat) {
        *lat = la;
    }
    return c;
}

// the unit's parameter that builds an operation
const char *ula_param(int op) {
    switch (op) {
    case O_QUO:
        return "DIV";
    case O_REM:
        return "MOD";
    case O_FQUO:
        return "F_DIV";
    }
    return MNE[op];
}

// the constant an operation gives on constants (sapho_iss.c's binop and unop):
// a is the memory word or the stack's top, b the accumulator
u64 fold2(int op, u64 a, u64 b) {
    i64 x = sx(a), y = sx(b);
    switch (op) {
    case ADD:
        return wd((i128)x + y);
    case MLT:
        return wd((i128)x * y);
    case MLH:
        return wd(((i128)x * y) >> NU);
    case SGN: {
        u64 m = (y < 0) ? wd(-(i128)y) : b;
        return (x < 0) ? wd(-(i128)sx(m)) : m;
    }
    case AND:
        return a & b;
    case ORR:
        return a | b;
    case XOR:
        return a ^ b;
    case LAN:
        return (a != 0 && b != 0) ? 1 : 0;
    case LOR:
        return (a != 0 || b != 0) ? 1 : 0;
    case LES:
        return (x < y) ? 1 : 0;
    case GRE:
        return (x > y) ? 1 : 0;
    case EQU:
        return (a == b) ? 1 : 0;
    case SHL:
        return (b >= (u64)NU) ? 0 : wd((i128)(a << b));
    case SHR:
        return (b >= (u64)NU) ? 0 : (a & MASK) >> b;
    case SRS:
        return (b >= (u64)NU) ? wd(x < 0 ? -1 : 0) : wd(x >> b);
    }
    return 0;
}

static u64 fft_rev(u64 x) {
    u64 lo = 0;
    int i;
    for (i = 0; i < FFTSIZ; i++) {
        if ((x >> i) & 1) {
            lo |= 1ull << (FFTSIZ - 1 - i);
        }
    }
    return (x & ~((1ull << FFTSIZ) - 1)) | lo;
}

u64 fold1(int op, u64 x) {
    switch (op) {
    case NEG:
        return wd(-(i128)sx(x));
    case ABS:
        return sx(x) < 0 ? wd(-(i128)sx(x)) : x;
    case PST:
        return sx(x) < 0 ? 0 : x;
    case NRM:
        return wd(sx(x) / NUGAIN);
    case INV:
        return wd(~(i64)x);
    case LIN:
        return (x == 0) ? 1 : 0;
    case O_FFTREV:
        return wd(fft_rev(x));
    }
    return 0;
}

// the delay of an operation, in adders of the word (a rough scale: --chain
// says how many fit in a cycle)
double op_cost(int op) {
    switch (op) {
    case MLT:
    case MLH:
        return 3.0;
    case AND:
    case ORR:
    case XOR:
    case INV:
    case O_FFTREV:
        return 0.2;
    case LAN:
    case LOR:
    case LIN:
    case EQU:
    case PST:
        return 0.5;
    case SGN:
        return 1.5;
    case F_ADD:
    case F_SU1:
    case F_SU2:
    case F_MLT:
    case I2F:
        return 4.5;
    case F2I:
    case F_SCL:
    case F_ROT:
        return 2.5;
    case F_LES:
    case F_GRE:
        return 2.0;
    case F_NEG:
    case F_ABS:
    case F_PST:
    case F_SGN:
    case XPO:
        return 1.0;
    case O_QUO:
    case O_REM:
    case O_FQUO:
        return 2.5;
    }
    return 1.0;
}
