// ----------------------------------------------------------------------------
// opcode handling in assembly ------------------------------------------------
// ----------------------------------------------------------------------------

// global includes
#include <string.h>
#include <stdio.h>

#include "../Headers/messages.h"
#include "../Headers/opcodes.h"

// ----------------------------------------------------------------------------
// local variables ------------------------------------------------------------
// ----------------------------------------------------------------------------

// the totals the usage report divides by; Scripts/check_isa.py holds them to
// the code (rule 9), so adding an opcode or an ALU block without updating them
// fails the regress instead of printing a wrong percentage
#define ISA_PARAMS 117 // distinct opcode parameters in ASMComp.l (eval_opcode's last argument)
// distinct ALU blocks an opcode can bring (the ALU rows of report_resources)
#define ULA_BLOCKS 36

int u_count = 0;             // ALU operations counter
int m_count = 0;             // opcode counter (parameter)
char m_name[ISA_PARAMS][64]; // opcode name (parameter): each enters once

// ----------------------------------------------------------------------------
// helper functions -----------------------------------------------------------
// ----------------------------------------------------------------------------

// checks whether an opcode has already been used
// if so, returns its index in the table
// if not, returns -1
int find_opc(char *val) {
    int ind = -1;

    for (int i = 0; i < m_count; i++) {
        if (strcmp(val, m_name[i]) == 0) {
            ind = i;
            break;
        }
    }

    return ind;
}

// a circuit that some opcodes bring to the processor, the same one for all of
// them: it is there once, however many of them the program has
typedef struct {
    int alu;            // 1: a block of the ALU, which the usage report counts
    const char *info;   // the message when the circuit enters the processor
    const char *ops[8]; // the opcodes that use it, then NULL
} resource;

// whether the opcode mne uses the circuit r
static int uses(const resource *r, const char *mne) {
    for (int i = 0; r->ops[i]; i++) {
        if (strcmp(r->ops[i], mne) == 0) {
            return 1;
        }
    }
    return 0;
}

// whether an opcode registered so far uses the circuit r
static int present(const resource *r) {
    for (int i = 0; i < m_count; i++) {
        if (uses(r, m_name[i])) {
            return 1;
        }
    }
    return 0;
}

// ----------------------------------------------------------------------------
// interface functions --------------------------------------------------------
// ----------------------------------------------------------------------------

char *opc_get(int i) {
    return m_name[i];
} // returns the opcode at index i
int opc_cnt() {
    return m_count;
} // returns the number of registered opcodes
int opc_ucnt() {
    return u_count;
} // returns the number of registered ALU operations
int opc_total() {
    return ISA_PARAMS;
} // returns how many opcode parameters exist
int opc_utotal() {
    return ULA_BLOCKS;
} // returns how many ALU blocks exist

// prints each circuit that mne brings to the processor and that no opcode
// registered so far has brought. opc_add calls it before it registers mne
static void report_resources(const char *mne) {
    // not static: the text of a message depends on the language of the run.
    // Scripts/check_isa.py reads the rows (rule 9): the ALU blocks are as many
    // as ULA_BLOCKS, and every opcode is one of ASMComp.l. An opcode that is
    // in no row (LOD, SET, JMP, NOP...) brings nothing worth a message
    const resource res[] = {
        // around the ALU
        {0, MSG_INFO_ARRAY_HANDLING, {"LDI", "ILI", "STI", "ISI"}},
        {0, MSG_INFO_BIT_REVERSE, {"ILI", "ISI"}},
        {0, MSG_INFO_INPUT_HANDLING, {"INN", "F_INN", "P_INN", "PF_INN", "BIN"}},
        {0, MSG_INFO_OUTPUT_HANDLING, {"OUT", "BOT"}},
        {0, MSG_INFO_STACK_MEMORY, {"CAL"}},
        {0, MSG_INFO_TOMA, {"TOM"}},
        {0, MSG_INFO_CADE, {"CAD"}},
        {0, MSG_INFO_TMB, {"TMB"}},
        {0, MSG_INFO_CDB, {"CDB"}},
        // blocks of the ALU: INC adds on the integer adder (#203), and MLH
        // takes the high word of the integer multiplier (#241)
        {1, MSG_INFO_INT2FLOAT, {"F_INN", "PF_INN", "I2F", "I2F_M", "P_I2F_M"}},
        {1, MSG_INFO_INT_ADDER, {"ADD", "S_ADD", "INC", "P_INC"}},
        {1, MSG_INFO_FLOAT_ADDER, {"F_ADD", "SF_ADD", "F_SU1", "F_SU2", "SF_SU1", "SF_SU2"}},
        {1, MSG_INFO_INT_MULT, {"MLT", "MLH", "S_MLH", "S_MLT"}},
        {1, MSG_INFO_FLOAT_MULT, {"F_MLT", "SF_MLT"}},
        {1, MSG_INFO_INT_DIV, {"DIV", "S_DIV"}},
        {1, MSG_INFO_FLOAT_DIV, {"F_DIV", "SF_DIV"}},
        {1, MSG_INFO_MODULO, {"MOD", "S_MOD"}},
        {1, MSG_INFO_INT_SIGN, {"SGN", "S_SGN"}},
        {1, MSG_INFO_FLOAT_SIGN, {"F_SGN", "SF_SGN"}},
        {1, MSG_INFO_INT_NEG, {"NEG", "NEG_M", "P_NEG_M"}},
        {1, MSG_INFO_FLOAT_NEG, {"F_NEG", "F_NEG_M", "PF_NEG_M"}},
        {1, MSG_INFO_INT_ABS, {"ABS", "ABS_M", "P_ABS_M"}},
        {1, MSG_INFO_FLOAT_ABS, {"F_ABS", "F_ABS_M", "PF_ABS_M"}},
        {1, MSG_INFO_INT_PSET, {"PST", "PST_M", "P_PST_M"}},
        {1, MSG_INFO_FLOAT_PSET, {"F_PST", "F_PST_M", "PF_PST_M"}},
        {1, MSG_INFO_NORM, {"NRM", "NRM_M", "P_NRM_M"}},
        {1, MSG_INFO_FLOAT2INT, {"F2I", "F2I_M", "P_F2I_M"}},
        {1, MSG_INFO_OP_AND, {"AND", "S_AND"}},
        {1, MSG_INFO_OP_OR, {"ORR", "S_ORR"}},
        {1, MSG_INFO_OP_XOR, {"XOR", "S_XOR"}},
        {1, MSG_INFO_OP_NOT, {"INV", "INV_M", "P_INV_M"}},
        {1, MSG_INFO_OP_LAND, {"LAN", "S_LAN"}},
        {1, MSG_INFO_OP_LOR, {"LOR", "S_LOR"}},
        {1, MSG_INFO_OP_LNOT, {"LIN", "LIN_M", "P_LIN_M"}},
        {1, MSG_INFO_OP_LES_INT, {"LES", "S_LES"}},
        {1, MSG_INFO_OP_LES_FLOAT, {"F_LES", "SF_LES"}},
        {1, MSG_INFO_OP_GRE_INT, {"GRE", "S_GRE"}},
        {1, MSG_INFO_OP_GRE_FLOAT, {"F_GRE", "SF_GRE"}},
        {1, MSG_INFO_OP_EQU, {"EQU", "S_EQU"}},
        {1, MSG_INFO_OP_SHL, {"SHL", "S_SHL"}},
        {1, MSG_INFO_OP_SHR, {"SHR", "S_SHR"}},
        {1, MSG_INFO_OP_SRS, {"SRS", "S_SRS"}},
        {1, MSG_INFO_FLOAT_SQRT, {"F_ROT"}},
        {1, MSG_INFO_FLOAT_SCL, {"F_SCL", "SF_SCL"}},
        {1, MSG_INFO_FLOAT_XPO, {"XPO", "XPO_M"}},
    };

    for (size_t i = 0; i < sizeof(res) / sizeof(res[0]); i++) {
        if (uses(&res[i], mne) && !present(&res[i])) {
            printf("%s", res[i].info);
            u_count += res[i].alu;
        }
    }
}

// adds a new opcode to the table
// mne can be empty (instructions that don't add resources, e.g. JMP)
void opc_add(char *mne) {
    if (mne[0] == '\0' || find_opc(mne) != -1) {
        return;
    }
    report_resources(mne);

    snprintf(m_name[m_count], sizeof(m_name[0]), "%s", mne);
    m_count++; // a mnemonic of the ISA: it fits
}

// checks whether the INN instruction is present
int opc_inn() {
    return (find_opc("INN") != -1) | (find_opc("P_INN") != -1) | (find_opc("F_INN") != -1) |
           (find_opc("PF_INN") != -1) | (find_opc("BIN") != -1);
} // BIN (#260) uses the input ports too
// checks whether the OUT instruction is present
int opc_out() {
    return find_opc("OUT") != -1 || find_opc("BOT") != -1;
} // BOT (#242) uses the output ports too
int opc_tom() {
    return find_opc("TOM") != -1 || find_opc("TMB") != -1;
} // TMB (#262) offers on toma_dado too
int opc_tmb() {
    return find_opc("TMB") != -1;
}
int opc_cdb() {
    return find_opc("CDB") != -1;
}
// checks whether the CAL instruction is present
int opc_cal() {
    return find_opc("CAL") != -1;
}

// checks whether the FFT's bit-reversed addressing is used: ILI or ISI (v[k))
int opc_fft() {
    return find_opc("ILI") != -1 || find_opc("ISI") != -1;
}

// checks whether norm() is used: NRM, NRM_M or P_NRM_M (x / NUGAIN)
int opc_norm() {
    return find_opc("NRM") != -1 || find_opc("NRM_M") != -1 || find_opc("P_NRM_M") != -1;
}

// whether the program has an opcode with op ("MLT", "DIV", "MOD") in its
// name, among the float ones (fl 1: F_ and SF_) or the int ones (fl 0): the
// multiplier and the dividers the processor gets; MLH (#241) brings the
// integer multiplier too
int opc_unit(const char *op, int fl) {
    if (!fl && strcmp(op, "MLT") == 0 && (find_opc("MLH") != -1 || find_opc("S_MLH") != -1)) {
        return 1;
    }
    for (int i = 0; i < m_count; i++) {
        if (strstr(m_name[i], op) && (strstr(m_name[i], "F_") != NULL) == fl) {
            return 1;
        }
    }
    return 0;
}

// checks whether any float opcode is present: every float mnemonic has F_ in
// its name (F_, SF_, PF_ prefixes, I2F_M), plus I2F, F2I and the XPO family
int opc_float() {
    for (int i = 0; i < m_count; i++) {
        if (strstr(m_name[i], "F_") || strstr(m_name[i], "I2F") || strstr(m_name[i], "F2I") ||
            strstr(m_name[i], "XPO")) {
            return 1;
        }
    }
    return 0;
}