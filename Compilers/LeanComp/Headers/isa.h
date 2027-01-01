// ----------------------------------------------------------------------------
// the instruction set (the numbers of Compilers/common/isa.tsv) ---------------
// ----------------------------------------------------------------------------

#ifndef LEAN_ISA_H
#define LEAN_ISA_H

#include "util.h"

enum {
    NOP = 0,
    LOD,
    P_LOD,
    LDI,
    ILI,
    SET,
    SET_P,
    STI,
    ISI,
    PSH,
    POP,
    INN,
    F_INN,
    P_INN,
    PF_INN,
    OUT,
    JMP,
    JIZ,
    JNZ,
    CAL,
    RET,
    TOM,
    CAD,
    ADD,
    S_ADD,
    MLT,
    S_MLT,
    DIV,
    S_DIV,
    MOD,
    S_MOD,
    SGN,
    S_SGN,
    F_ADD,
    SF_ADD,
    F_SU1,
    F_SU2,
    SF_SU1,
    SF_SU2,
    F_MLT,
    SF_MLT,
    F_DIV,
    SF_DIV,
    F_SGN,
    SF_SGN,
    F_SCL,
    SF_SCL,
    NEG,
    NEG_M,
    P_NEG_M,
    ABS,
    ABS_M,
    P_ABS_M,
    PST,
    PST_M,
    P_PST_M,
    NRM,
    NRM_M,
    P_NRM_M,
    INV,
    INV_M,
    P_INV_M,
    LIN,
    LIN_M,
    P_LIN_M,
    F_NEG,
    F_NEG_M,
    PF_NEG_M,
    F_ABS,
    F_ABS_M,
    PF_ABS_M,
    F_PST,
    F_PST_M,
    PF_PST_M,
    F_ROT,
    XPO,
    XPO_M,
    I2F,
    I2F_M,
    P_I2F_M,
    F2I,
    F2I_M,
    P_F2I_M,
    AND,
    S_AND,
    ORR,
    S_ORR,
    XOR,
    S_XOR,
    LAN,
    S_LAN,
    LOR,
    S_LOR,
    LES,
    S_LES,
    GRE,
    S_GRE,
    EQU,
    S_EQU,
    F_LES,
    SF_LES,
    F_GRE,
    SF_GRE,
    SHL,
    S_SHL,
    SHR,
    S_SHR,
    SRS,
    S_SRS,
    INC,
    P_INC,
    QUO,
    REM,
    F_QUO,
    MLH,
    S_MLH,
    BOT,
    BIN,
    TMB,
    CDB,
    NOPCODES
};

// the operations of the graph: an instruction without its P_, S_ or _M, which
// only say where the operands come from. FFTREV and none other is not an opcode
enum { O_FFTREV = NOPCODES, O_QUO, O_REM, O_FQUO, O_SUB };

// how an instruction takes its operands
enum { F_NONE, F_BIN_M, F_BIN_S, F_UN_A, F_UN_M, F_UN_PM };

extern const char *const MNE[NOPCODES];
extern int HAS_IDIV; // the program has an integer division: F_DIV shares its divider

int op_form(int op, int *base);
int ula_code(int op, int *start, int *lat);
const char *ula_param(int op);
u64 fold2(int op, u64 a, u64 b);
u64 fold1(int op, u64 x);
double op_cost(int op);

#endif // LEAN_ISA_H
