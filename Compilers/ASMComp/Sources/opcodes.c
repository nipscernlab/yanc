// ----------------------------------------------------------------------------
// opcode handling in assembly ------------------------------------------------
// ----------------------------------------------------------------------------

#define NMNEMAX 999999 // switch to dynamic array later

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
// distinct ALU blocks opc_add can instantiate (its MSG_INFO_*; u_count++ lines)
#define ULA_BLOCKS 36

int u_count = 0;          // ALU operations counter
int m_count = 0;          // opcode counter (parameter)
char m_name[NMNEMAX][64]; // opcode name    (parameter)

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

// adds a new opcode to the table
// mne can be empty (instructions that don't add resources, e.g. JMP)
void opc_add(char *mne) {
    // if the opcode hasn't been registered yet...
    if ((find_opc(mne) == -1) && (strcmp(mne, "") != 0)) {
        // --------------------------------------------------------------------
        // first emit an info saying the resource will be used ----------------
        // --------------------------------------------------------------------

        // no message for   LOD yet
        // no message for P_LOD yet

        if (strcmp(mne, "LDI") == 0) {
            // if the array-handling circuit isn't there yet, write the info
            if ((find_opc("LDI") == -1) && (find_opc("STI") == -1) && (find_opc("ILI") == -1) &&
                (find_opc("ISI") == -1)) {
                printf(MSG_INFO_ARRAY_HANDLING);
            }
        }

        if (strcmp(mne, "ILI") == 0) {
            // if the array-handling circuit isn't there yet, write the info
            if ((find_opc("LDI") == -1) && (find_opc("STI") == -1) && (find_opc("ILI") == -1) &&
                (find_opc("ISI") == -1)) {
                printf(MSG_INFO_ARRAY_HANDLING);
            }

            // if the bit-reverse circuit isn't there yet, write the info
            if ((find_opc("ILI") == -1) && (find_opc("ISI") == -1)) {
                printf(MSG_INFO_BIT_REVERSE);
            }
        }

        // no message for SET   yet
        // no message for SET_P yet

        if (strcmp(mne, "STI") == 0) {
            // if the array-handling circuit isn't there yet, write the info
            if ((find_opc("LDI") == -1) && (find_opc("STI") == -1) && (find_opc("ILI") == -1) &&
                (find_opc("ISI") == -1)) {
                printf(MSG_INFO_ARRAY_HANDLING);
            }
        }

        if (strcmp(mne, "ISI") == 0) {
            // if the array-handling circuit isn't there yet, write the info
            if ((find_opc("LDI") == -1) && (find_opc("STI") == -1) && (find_opc("ILI") == -1) &&
                (find_opc("ISI") == -1)) {
                printf(MSG_INFO_ARRAY_HANDLING);
            }

            // if the bit-reverse circuit isn't there yet, write the info
            if ((find_opc("ILI") == -1) && (find_opc("ISI") == -1)) {
                printf(MSG_INFO_BIT_REVERSE);
            }
        }

        // no message for PSH yet
        // no message for POP yet

        if (strcmp(mne, "INN") == 0) {
            // if the input-handling circuit isn't there yet, write the info
            if (!opc_inn()) {
                printf(MSG_INFO_INPUT_HANDLING);
            }
        }

        if (strcmp(mne, "F_INN") == 0) {
            // if the input-handling circuit isn't there yet, write the info
            if (!opc_inn()) {
                printf(MSG_INFO_INPUT_HANDLING);
            }

            // if the int2float circuit isn't there yet, write the info
            if ((find_opc("F_INN") == -1) && (find_opc("PF_INN") == -1) &&
                (find_opc("I2F") == -1) && (find_opc("I2F_M") == -1) &&
                (find_opc("P_I2F_M") == -1)) {
                printf(MSG_INFO_INT2FLOAT);
                u_count++;
            }
        }

        if (strcmp(mne, "P_INN") == 0) {
            // if the input-handling circuit isn't there yet, write the info
            if (!opc_inn()) {
                printf(MSG_INFO_INPUT_HANDLING);
            }
        }

        if (strcmp(mne, "PF_INN") == 0) {
            // if the input-handling circuit isn't there yet, write the info
            if (!opc_inn()) {
                printf(MSG_INFO_INPUT_HANDLING);
            }

            // if the int2float circuit isn't there yet, write the info
            if ((find_opc("F_INN") == -1) && (find_opc("PF_INN") == -1) &&
                (find_opc("I2F") == -1) && (find_opc("I2F_M") == -1) &&
                (find_opc("P_I2F_M") == -1)) {
                printf(MSG_INFO_INT2FLOAT);
                u_count++;
            }
        }

        // the burst in reads the input ports as INN does (#260)
        if (strcmp(mne, "BIN") == 0 && !opc_inn()) {
            printf(MSG_INFO_INPUT_HANDLING);
        }

        if ((strcmp(mne, "OUT") == 0 && find_opc("BOT") == -1) ||
            (strcmp(mne, "BOT") == 0 && find_opc("OUT") == -1)) {
            printf(MSG_INFO_OUTPUT_HANDLING);
        }

        // no message for JMP yet
        // no message for JIZ yet
        // no message for JNZ yet

        if (strcmp(mne, "CAL") == 0) {
            printf(MSG_INFO_STACK_MEMORY);
        }

        // no message for RET yet

        if (strcmp(mne, "TOM") == 0) {
            printf(MSG_INFO_TOMA);
        }

        if (strcmp(mne, "CAD") == 0) {
            printf(MSG_INFO_CADE);
        }

        // the link bursts (#262)
        if (strcmp(mne, "TMB") == 0) {
            printf(MSG_INFO_TMB);
        }

        if (strcmp(mne, "CDB") == 0) {
            printf(MSG_INFO_CDB);
        }

        if (strcmp(mne, "ADD") == 0) {
            // if the integer adder circuit isn't there yet, write the info
            if ((find_opc("ADD") == -1) && (find_opc("S_ADD") == -1) && (find_opc("ADD_V") == -1) &&
                (find_opc("INC") == -1) && (find_opc("P_INC") == -1)) {
                printf(MSG_INFO_INT_ADDER);
                u_count++;
            }
        }

        if (strcmp(mne, "S_ADD") == 0) {
            // if the integer adder circuit isn't there yet, write the info
            if ((find_opc("ADD") == -1) && (find_opc("S_ADD") == -1) && (find_opc("ADD_V") == -1) &&
                (find_opc("INC") == -1) && (find_opc("P_INC") == -1)) {
                printf(MSG_INFO_INT_ADDER);
                u_count++;
            }
        }

        // INC and P_INC add 1 on the integer adder (#203)
        if ((strcmp(mne, "INC") == 0) || (strcmp(mne, "P_INC") == 0)) {
            // if the integer adder circuit isn't there yet, write the info
            if ((find_opc("ADD") == -1) && (find_opc("S_ADD") == -1) && (find_opc("ADD_V") == -1) &&
                (find_opc("INC") == -1) && (find_opc("P_INC") == -1)) {
                printf(MSG_INFO_INT_ADDER);
                u_count++;
            }
        }

        if (strcmp(mne, "F_ADD") == 0) {
            // if the float adder circuit isn't there yet, write the info
            if ((find_opc("F_ADD") == -1) && (find_opc("SF_ADD") == -1) &&
                (find_opc("F_ADD_V") == -1) && (find_opc("F_SU1") == -1) &&
                (find_opc("F_SU2") == -1) && (find_opc("SF_SU1") == -1) &&
                (find_opc("SF_SU2") == -1)) {
                printf(MSG_INFO_FLOAT_ADDER);
                u_count++;
            }
        }

        if (strcmp(mne, "SF_ADD") == 0) {
            // if the float adder circuit isn't there yet, write the info
            if ((find_opc("F_ADD") == -1) && (find_opc("SF_ADD") == -1) &&
                (find_opc("F_ADD_V") == -1) && (find_opc("F_SU1") == -1) &&
                (find_opc("F_SU2") == -1) && (find_opc("SF_SU1") == -1) &&
                (find_opc("SF_SU2") == -1)) {
                printf(MSG_INFO_FLOAT_ADDER);
                u_count++;
            }
        }

        if (strcmp(mne, "MLT") == 0 || strcmp(mne, "MLH") == 0 || strcmp(mne, "S_MLH") == 0) {
            // if the integer multiplier circuit isn't there yet, write the info
            // (MLH, #241, takes the high word of the same multiplier)
            if ((find_opc("MLT") == -1) && (find_opc("S_MLT") == -1) && (find_opc("MLT_V") == -1) &&
                (find_opc("MLH") == -1) && (find_opc("S_MLH") == -1)) {
                printf(MSG_INFO_INT_MULT);
                u_count++;
            }
        }

        if (strcmp(mne, "S_MLT") == 0) {
            // if the integer multiplier circuit isn't there yet, write the info
            if ((find_opc("MLT") == -1) && (find_opc("S_MLT") == -1) && (find_opc("MLT_V") == -1) &&
                (find_opc("MLH") == -1) && (find_opc("S_MLH") == -1)) {
                printf(MSG_INFO_INT_MULT);
                u_count++;
            }
        }

        if (strcmp(mne, "F_MLT") == 0) {
            // if the float-point multiplier circuit isn't there yet, write the info
            if ((find_opc("F_MLT") == -1) && (find_opc("SF_MLT") == -1) &&
                (find_opc("F_MLT_V") == -1)) {
                printf(MSG_INFO_FLOAT_MULT);
                u_count++;
            }
        }

        if (strcmp(mne, "SF_MLT") == 0) {
            // if the float-point multiplier circuit isn't there yet, write the info
            if ((find_opc("F_MLT") == -1) && (find_opc("SF_MLT") == -1) &&
                (find_opc("F_MLT_V") == -1)) {
                printf(MSG_INFO_FLOAT_MULT);
                u_count++;
            }
        }

        if (strcmp(mne, "DIV") == 0) {
            // if the integer divider circuit isn't there yet, write the info
            if ((find_opc("DIV") == -1) && (find_opc("S_DIV") == -1)) {
                printf(MSG_INFO_INT_DIV);
                u_count++;
            }
        }

        if (strcmp(mne, "S_DIV") == 0) {
            // if the integer divider circuit isn't there yet, write the info
            if ((find_opc("DIV") == -1) && (find_opc("S_DIV") == -1)) {
                printf(MSG_INFO_INT_DIV);
                u_count++;
            }
        }

        if (strcmp(mne, "F_DIV") == 0) {
            // if the float-point divider circuit isn't there yet, write the info
            if ((find_opc("F_DIV") == -1) && (find_opc("SF_DIV") == -1)) {
                printf(MSG_INFO_FLOAT_DIV);
                u_count++;
            }
        }

        if (strcmp(mne, "SF_DIV") == 0) {
            // if the float-point divider circuit isn't there yet, write the info
            if ((find_opc("F_DIV") == -1) && (find_opc("SF_DIV") == -1)) {
                printf(MSG_INFO_FLOAT_DIV);
                u_count++;
            }
        }

        if (strcmp(mne, "MOD") == 0) {
            // if the integer modulo circuit isn't there yet, write the info
            if ((find_opc("MOD") == -1) && (find_opc("S_MOD") == -1)) {
                printf(MSG_INFO_MODULO);
                u_count++;
            }
        }

        if (strcmp(mne, "S_MOD") == 0) {
            // if the integer modulo circuit isn't there yet, write the info
            if ((find_opc("MOD") == -1) && (find_opc("S_MOD") == -1)) {
                printf(MSG_INFO_MODULO);
                u_count++;
            }
        }

        if (strcmp(mne, "SGN") == 0) {
            // if the integer sign circuit isn't there yet, write the info
            if ((find_opc("SGN") == -1) && (find_opc("S_SGN") == -1)) {
                printf(MSG_INFO_INT_SIGN);
                u_count++;
            }
        }

        if (strcmp(mne, "S_SGN") == 0) {
            // if the integer sign circuit isn't there yet, write the info
            if ((find_opc("SGN") == -1) && (find_opc("S_SGN") == -1)) {
                printf(MSG_INFO_INT_SIGN);
                u_count++;
            }
        }

        if (strcmp(mne, "F_SGN") == 0) {
            // if the float-point sign circuit isn't there yet, write the info
            if ((find_opc("F_SGN") == -1) && (find_opc("SF_SGN") == -1)) {
                printf(MSG_INFO_FLOAT_SIGN);
                u_count++;
            }
        }

        if (strcmp(mne, "SF_SGN") == 0) {
            // if the float-point sign circuit isn't there yet, write the info
            if ((find_opc("F_SGN") == -1) && (find_opc("SF_SGN") == -1)) {
                printf(MSG_INFO_FLOAT_SIGN);
                u_count++;
            }
        }

        if (strcmp(mne, "NEG") == 0) {
            // if the integer negation circuit isn't there yet, write the info
            if ((find_opc("NEG") == -1) && (find_opc("NEG_M") == -1) &&
                (find_opc("P_NEG_M") == -1)) {
                printf(MSG_INFO_INT_NEG);
                u_count++;
            }
        }

        if (strcmp(mne, "NEG_M") == 0) {
            // if the integer negation circuit isn't there yet, write the info
            if ((find_opc("NEG") == -1) && (find_opc("NEG_M") == -1) &&
                (find_opc("P_NEG_M") == -1)) {
                printf(MSG_INFO_INT_NEG);
                u_count++;
            }
        }

        if (strcmp(mne, "P_NEG_M") == 0) {
            // if the integer negation circuit isn't there yet, write the info
            if ((find_opc("NEG") == -1) && (find_opc("NEG_M") == -1) &&
                (find_opc("P_NEG_M") == -1)) {
                printf(MSG_INFO_INT_NEG);
                u_count++;
            }
        }

        if (strcmp(mne, "F_NEG") == 0) {
            // if the float-point negation circuit isn't there yet, write the info
            if ((find_opc("F_NEG") == -1) && (find_opc("F_NEG_M") == -1) &&
                (find_opc("PF_NEG_M") == -1)) {
                printf(MSG_INFO_FLOAT_NEG);
                u_count++;
            }
        }

        if (strcmp(mne, "F_NEG_M") == 0) {
            // if the float-point negation circuit isn't there yet, write the info
            if ((find_opc("F_NEG") == -1) && (find_opc("F_NEG_M") == -1) &&
                (find_opc("PF_NEG_M") == -1)) {
                printf(MSG_INFO_FLOAT_NEG);
                u_count++;
            }
        }

        if (strcmp(mne, "PF_NEG_M") == 0) {
            // if the float-point negation circuit isn't there yet, write the info
            if ((find_opc("F_NEG") == -1) && (find_opc("F_NEG_M") == -1) &&
                (find_opc("PF_NEG_M") == -1)) {
                printf(MSG_INFO_FLOAT_NEG);
                u_count++;
            }
        }

        if (strcmp(mne, "ABS") == 0) {
            // if the integer absolute-value circuit isn't there yet, write the info
            if ((find_opc("ABS") == -1) && (find_opc("ABS_M") == -1) &&
                (find_opc("P_ABS_M") == -1)) {
                printf(MSG_INFO_INT_ABS);
                u_count++;
            }
        }

        if (strcmp(mne, "ABS_M") == 0) {
            // if the integer absolute-value circuit isn't there yet, write the info
            if ((find_opc("ABS") == -1) && (find_opc("ABS_M") == -1) &&
                (find_opc("P_ABS_M") == -1)) {
                printf(MSG_INFO_INT_ABS);
                u_count++;
            }
        }

        if (strcmp(mne, "P_ABS_M") == 0) {
            // if the integer absolute-value circuit isn't there yet, write the info
            if ((find_opc("ABS") == -1) && (find_opc("ABS_M") == -1) &&
                (find_opc("P_ABS_M") == -1)) {
                printf(MSG_INFO_INT_ABS);
                u_count++;
            }
        }

        if (strcmp(mne, "F_ABS") == 0) {
            // if the float-point absolute-value circuit isn't there yet, write the info
            if ((find_opc("F_ABS") == -1) && (find_opc("F_ABS_M") == -1) &&
                (find_opc("PF_ABS_M") == -1)) {
                printf(MSG_INFO_FLOAT_ABS);
                u_count++;
            }
        }

        if (strcmp(mne, "F_ABS_M") == 0) {
            // if the float-point absolute-value circuit isn't there yet, write the info
            if ((find_opc("F_ABS") == -1) && (find_opc("F_ABS_M") == -1) &&
                (find_opc("PF_ABS_M") == -1)) {
                printf(MSG_INFO_FLOAT_ABS);
                u_count++;
            }
        }

        if (strcmp(mne, "PF_ABS_M") == 0) {
            // if the float-point absolute-value circuit isn't there yet, write the info
            if ((find_opc("F_ABS") == -1) && (find_opc("F_ABS_M") == -1) &&
                (find_opc("PF_ABS_M") == -1)) {
                printf(MSG_INFO_FLOAT_ABS);
                u_count++;
            }
        }

        if (strcmp(mne, "PST") == 0) {
            // if the integer pset circuit isn't there yet, write the info
            if ((find_opc("PST") == -1) && (find_opc("PST_M") == -1) &&
                (find_opc("P_PST_M") == -1)) {
                printf(MSG_INFO_INT_PSET);
                u_count++;
            }
        }

        if (strcmp(mne, "PST_M") == 0) {
            // if the integer pset circuit isn't there yet, write the info
            if ((find_opc("PST") == -1) && (find_opc("PST_M") == -1) &&
                (find_opc("P_PST_M") == -1)) {
                printf(MSG_INFO_INT_PSET);
                u_count++;
            }
        }

        if (strcmp(mne, "P_PST_M") == 0) {
            // if the integer pset circuit isn't there yet, write the info
            if ((find_opc("PST") == -1) && (find_opc("PST_M") == -1) &&
                (find_opc("P_PST_M") == -1)) {
                printf(MSG_INFO_INT_PSET);
                u_count++;
            }
        }

        if (strcmp(mne, "F_PST") == 0) {
            // if the float-point pset circuit isn't there yet, write the info
            if ((find_opc("F_PST") == -1) && (find_opc("F_PST_M") == -1) &&
                (find_opc("PF_PST_M") == -1)) {
                printf(MSG_INFO_FLOAT_PSET);
                u_count++;
            }
        }

        if (strcmp(mne, "F_PST_M") == 0) {
            // if the float-point pset circuit isn't there yet, write the info
            if ((find_opc("F_PST") == -1) && (find_opc("F_PST_M") == -1) &&
                (find_opc("PF_PST_M") == -1)) {
                printf(MSG_INFO_FLOAT_PSET);
                u_count++;
            }
        }

        if (strcmp(mne, "PF_PST_M") == 0) {
            // if the float-point pset circuit isn't there yet, write the info
            if ((find_opc("F_PST") == -1) && (find_opc("F_PST_M") == -1) &&
                (find_opc("PF_PST_M") == -1)) {
                printf(MSG_INFO_FLOAT_PSET);
                u_count++;
            }
        }

        if (strcmp(mne, "NRM") == 0) {
            // if the normalization circuit isn't there yet, write the info
            if ((find_opc("NRM") == -1) && (find_opc("NRM_M") == -1) &&
                (find_opc("P_NRM_M") == -1)) {
                printf(MSG_INFO_NORM);
                u_count++;
            }
        }

        if (strcmp(mne, "NRM_M") == 0) {
            // if the normalization circuit isn't there yet, write the info
            if ((find_opc("NRM") == -1) && (find_opc("NRM_M") == -1) &&
                (find_opc("P_NRM_M") == -1)) {
                printf(MSG_INFO_NORM);
                u_count++;
            }
        }

        if (strcmp(mne, "P_NRM_M") == 0) {
            // if the normalization circuit isn't there yet, write the info
            if ((find_opc("NRM") == -1) && (find_opc("NRM_M") == -1) &&
                (find_opc("P_NRM_M") == -1)) {
                printf(MSG_INFO_NORM);
                u_count++;
            }
        }

        if (strcmp(mne, "I2F") == 0) {
            // if the int2float circuit isn't there yet, write the info
            if ((find_opc("F_INN") == -1) && (find_opc("PF_INN") == -1) &&
                (find_opc("I2F") == -1) && (find_opc("I2F_M") == -1) &&
                (find_opc("P_I2F_M") == -1)) {
                printf(MSG_INFO_INT2FLOAT);
                u_count++;
            }
        }

        if (strcmp(mne, "I2F_M") == 0) {
            // if the int2float circuit isn't there yet, write the info
            if ((find_opc("F_INN") == -1) && (find_opc("PF_INN") == -1) &&
                (find_opc("I2F") == -1) && (find_opc("I2F_M") == -1) &&
                (find_opc("P_I2F_M") == -1)) {
                printf(MSG_INFO_INT2FLOAT);
                u_count++;
            }
        }

        if (strcmp(mne, "P_I2F_M") == 0) {
            // if the int2float circuit isn't there yet, write the info
            if ((find_opc("F_INN") == -1) && (find_opc("PF_INN") == -1) &&
                (find_opc("I2F") == -1) && (find_opc("I2F_M") == -1) &&
                (find_opc("P_I2F_M") == -1)) {
                printf(MSG_INFO_INT2FLOAT);
                u_count++;
            }
        }

        if (strcmp(mne, "F2I") == 0) {
            // if the float2int circuit isn't there yet, write the info
            if ((find_opc("F2I") == -1) && (find_opc("F2I_M") == -1) &&
                (find_opc("P_F2I_M") == -1)) {
                printf(MSG_INFO_FLOAT2INT);
                u_count++;
            }
        }

        if (strcmp(mne, "F2I_M") == 0) {
            // if the float2int circuit isn't there yet, write the info
            if ((find_opc("F2I") == -1) && (find_opc("F2I_M") == -1) &&
                (find_opc("P_F2I_M") == -1)) {
                printf(MSG_INFO_FLOAT2INT);
                u_count++;
            }
        }

        if (strcmp(mne, "P_F2I_M") == 0) {
            // if the float2int circuit isn't there yet, write the info
            if ((find_opc("F2I") == -1) && (find_opc("F2I_M") == -1) &&
                (find_opc("P_F2I_M") == -1)) {
                printf(MSG_INFO_FLOAT2INT);
                u_count++;
            }
        }

        if (strcmp(mne, "AND") == 0) {
            // if the and circuit isn't there yet, write the info
            if ((find_opc("AND") == -1) && (find_opc("S_AND") == -1)) {
                printf(MSG_INFO_OP_AND);
                u_count++;
            }
        }

        if (strcmp(mne, "S_AND") == 0) {
            // if the and circuit isn't there yet, write the info
            if ((find_opc("AND") == -1) && (find_opc("S_AND") == -1)) {
                printf(MSG_INFO_OP_AND);
                u_count++;
            }
        }

        if (strcmp(mne, "ORR") == 0) {
            // if the or circuit isn't there yet, write the info
            if ((find_opc("ORR") == -1) && (find_opc("S_ORR") == -1)) {
                printf(MSG_INFO_OP_OR);
                u_count++;
            }
        }

        if (strcmp(mne, "S_ORR") == 0) {
            // if the or circuit isn't there yet, write the info
            if ((find_opc("ORR") == -1) && (find_opc("S_ORR") == -1)) {
                printf(MSG_INFO_OP_OR);
                u_count++;
            }
        }

        if (strcmp(mne, "XOR") == 0) {
            // if the xor circuit isn't there yet, write the info
            if ((find_opc("XOR") == -1) && (find_opc("S_XOR") == -1)) {
                printf(MSG_INFO_OP_XOR);
                u_count++;
            }
        }

        if (strcmp(mne, "S_XOR") == 0) {
            // if the xor circuit isn't there yet, write the info
            if ((find_opc("XOR") == -1) && (find_opc("S_XOR") == -1)) {
                printf(MSG_INFO_OP_XOR);
                u_count++;
            }
        }

        if (strcmp(mne, "INV") == 0) {
            // if the not circuit isn't there yet, write the info
            if ((find_opc("INV") == -1) && (find_opc("INV_M") == -1) &&
                (find_opc("P_INV_M") == -1)) {
                printf(MSG_INFO_OP_NOT);
                u_count++;
            }
        }

        if (strcmp(mne, "INV_M") == 0) {
            // if the not circuit isn't there yet, write the info
            if ((find_opc("INV") == -1) && (find_opc("INV_M") == -1) &&
                (find_opc("P_INV_M") == -1)) {
                printf(MSG_INFO_OP_NOT);
                u_count++;
            }
        }

        if (strcmp(mne, "P_INV_M") == 0) {
            // if the not circuit isn't there yet, write the info
            if ((find_opc("INV") == -1) && (find_opc("INV_M") == -1) &&
                (find_opc("P_INV_M") == -1)) {
                printf(MSG_INFO_OP_NOT);
                u_count++;
            }
        }

        if (strcmp(mne, "LAN") == 0) {
            // if the and circuit isn't there yet, write the info
            if ((find_opc("LAN") == -1) && (find_opc("S_LAN") == -1)) {
                printf(MSG_INFO_OP_LAND);
                u_count++;
            }
        }

        if (strcmp(mne, "S_LAN") == 0) {
            // if the and circuit isn't there yet, write the info
            if ((find_opc("LAN") == -1) && (find_opc("S_LAN") == -1)) {
                printf(MSG_INFO_OP_LAND);
                u_count++;
            }
        }

        if (strcmp(mne, "LOR") == 0) {
            // if the or circuit isn't there yet, write the info
            if ((find_opc("LOR") == -1) && (find_opc("S_LOR") == -1)) {
                printf(MSG_INFO_OP_LOR);
                u_count++;
            }
        }

        if (strcmp(mne, "S_LOR") == 0) {
            // if the or circuit isn't there yet, write the info
            if ((find_opc("LOR") == -1) && (find_opc("S_LOR") == -1)) {
                printf(MSG_INFO_OP_LOR);
                u_count++;
            }
        }

        if (strcmp(mne, "LIN") == 0) {
            // if the not circuit isn't there yet, write the info
            if ((find_opc("LIN") == -1) && (find_opc("LIN_M") == -1) &&
                (find_opc("P_LIN_M") == -1)) {
                printf(MSG_INFO_OP_LNOT);
                u_count++;
            }
        }

        if (strcmp(mne, "LIN_M") == 0) {
            // if the not circuit isn't there yet, write the info
            if ((find_opc("LIN") == -1) && (find_opc("LIN_M") == -1) &&
                (find_opc("P_LIN_M") == -1)) {
                printf(MSG_INFO_OP_LNOT);
                u_count++;
            }
        }

        if (strcmp(mne, "P_LIN_M") == 0) {
            // if the not circuit isn't there yet, write the info
            if ((find_opc("LIN") == -1) && (find_opc("LIN_M") == -1) &&
                (find_opc("P_LIN_M") == -1)) {
                printf(MSG_INFO_OP_LNOT);
                u_count++;
            }
        }

        if (strcmp(mne, "LES") == 0) {
            // if the less-than circuit for int isn't there yet, write the info
            if ((find_opc("LES") == -1) && (find_opc("S_LES") == -1)) {
                printf(MSG_INFO_OP_LES_INT);
                u_count++;
            }
        }

        if (strcmp(mne, "S_LES") == 0) {
            // if the less-than circuit for int isn't there yet, write the info
            if ((find_opc("LES") == -1) && (find_opc("S_LES") == -1)) {
                printf(MSG_INFO_OP_LES_INT);
                u_count++;
            }
        }

        if (strcmp(mne, "F_LES") == 0) {
            // if the less-than circuit for float isn't there yet, write the info
            if ((find_opc("F_LES") == -1) && (find_opc("SF_LES") == -1)) {
                printf(MSG_INFO_OP_LES_FLOAT);
                u_count++;
            }
        }

        if (strcmp(mne, "SF_LES") == 0) {
            // if the less-than circuit for float isn't there yet, write the info
            if ((find_opc("F_LES") == -1) && (find_opc("SF_LES") == -1)) {
                printf(MSG_INFO_OP_LES_FLOAT);
                u_count++;
            }
        }

        if (strcmp(mne, "GRE") == 0) {
            // if the greater-than circuit for int isn't there yet, write the info
            if ((find_opc("GRE") == -1) && (find_opc("S_GRE") == -1)) {
                printf(MSG_INFO_OP_GRE_INT);
                u_count++;
            }
        }

        if (strcmp(mne, "S_GRE") == 0) {
            // if the greater-than circuit for int isn't there yet, write the info
            if ((find_opc("GRE") == -1) && (find_opc("S_GRE") == -1)) {
                printf(MSG_INFO_OP_GRE_INT);
                u_count++;
            }
        }

        if (strcmp(mne, "F_GRE") == 0) {
            // if the greater-than circuit for float isn't there yet, write the info
            if ((find_opc("F_GRE") == -1) && (find_opc("SF_GRE") == -1)) {
                printf(MSG_INFO_OP_GRE_FLOAT);
                u_count++;
            }
        }

        if (strcmp(mne, "SF_GRE") == 0) {
            // if the greater-than circuit for float isn't there yet, write the info
            if ((find_opc("F_GRE") == -1) && (find_opc("SF_GRE") == -1)) {
                printf(MSG_INFO_OP_GRE_FLOAT);
                u_count++;
            }
        }

        if (strcmp(mne, "EQU") == 0) {
            // if the equal-to circuit isn't there yet, write the info
            if ((find_opc("EQU") == -1) && (find_opc("S_EQU") == -1)) {
                printf(MSG_INFO_OP_EQU);
                u_count++;
            }
        }

        if (strcmp(mne, "S_EQU") == 0) {
            // if the equal-to circuit isn't there yet, write the info
            if ((find_opc("EQU") == -1) && (find_opc("S_EQU") == -1)) {
                printf(MSG_INFO_OP_EQU);
                u_count++;
            }
        }

        if (strcmp(mne, "SHL") == 0) {
            // if the left-shift circuit isn't there yet, write the info
            if ((find_opc("SHL") == -1) && (find_opc("S_SHL") == -1)) {
                printf(MSG_INFO_OP_SHL);
                u_count++;
            }
        }

        if (strcmp(mne, "S_SHL") == 0) {
            // if the left-shift circuit isn't there yet, write the info
            if ((find_opc("SHL") == -1) && (find_opc("S_SHL") == -1)) {
                printf(MSG_INFO_OP_SHL);
                u_count++;
            }
        }

        if (strcmp(mne, "SHR") == 0) {
            // if the right-shift circuit isn't there yet, write the info
            if ((find_opc("SHR") == -1) && (find_opc("S_SHR") == -1)) {
                printf(MSG_INFO_OP_SHR);
                u_count++;
            }
        }

        if (strcmp(mne, "S_SHR") == 0) {
            // if the right-shift circuit isn't there yet, write the info
            if ((find_opc("SHR") == -1) && (find_opc("S_SHR") == -1)) {
                printf(MSG_INFO_OP_SHR);
                u_count++;
            }
        }

        if (strcmp(mne, "SRS") == 0) {
            // if the signed right-shift circuit isn't there yet, write the info
            if ((find_opc("SRS") == -1) && (find_opc("S_SRS") == -1)) {
                printf(MSG_INFO_OP_SRS);
                u_count++;
            }
        }

        if (strcmp(mne, "S_SRS") == 0) {
            // if the signed right-shift circuit isn't there yet, write the info
            if ((find_opc("SRS") == -1) && (find_opc("S_SRS") == -1)) {
                printf(MSG_INFO_OP_SRS);
                u_count++;
            }
        }

        // no message for NOP

        if (strcmp(mne, "F_ROT") == 0) {
            // if opcode F_ROT isn't there yet, write the info
            if (find_opc("F_ROT") == -1) {
                printf(MSG_INFO_FLOAT_SQRT);
                u_count++;
            }
        }

        if (strcmp(mne, "F_SU1") == 0) {
            // if the float adder circuit isn't there yet, write the info
            if ((find_opc("F_ADD") == -1) && (find_opc("SF_ADD") == -1) &&
                (find_opc("F_ADD_V") == -1) && (find_opc("F_SU1") == -1) &&
                (find_opc("F_SU2") == -1) && (find_opc("SF_SU1") == -1) &&
                (find_opc("SF_SU2") == -1)) {
                printf(MSG_INFO_FLOAT_ADDER);
                u_count++;
            }
        }

        if (strcmp(mne, "F_SU2") == 0) {
            // if the float adder circuit isn't there yet, write the info
            if ((find_opc("F_ADD") == -1) && (find_opc("SF_ADD") == -1) &&
                (find_opc("F_ADD_V") == -1) && (find_opc("F_SU1") == -1) &&
                (find_opc("F_SU2") == -1) && (find_opc("SF_SU1") == -1) &&
                (find_opc("SF_SU2") == -1)) {
                printf(MSG_INFO_FLOAT_ADDER);
                u_count++;
            }
        }

        if (strcmp(mne, "SF_SU1") == 0) {
            // if the float adder circuit isn't there yet, write the info
            if ((find_opc("F_ADD") == -1) && (find_opc("SF_ADD") == -1) &&
                (find_opc("F_ADD_V") == -1) && (find_opc("F_SU1") == -1) &&
                (find_opc("F_SU2") == -1) && (find_opc("SF_SU1") == -1) &&
                (find_opc("SF_SU2") == -1)) {
                printf(MSG_INFO_FLOAT_ADDER);
                u_count++;
            }
        }

        if (strcmp(mne, "SF_SU2") == 0) {
            // if the float adder circuit isn't there yet, write the info
            if ((find_opc("F_ADD") == -1) && (find_opc("SF_ADD") == -1) &&
                (find_opc("F_ADD_V") == -1) && (find_opc("F_SU1") == -1) &&
                (find_opc("F_SU2") == -1) && (find_opc("SF_SU1") == -1) &&
                (find_opc("SF_SU2") == -1)) {
                printf(MSG_INFO_FLOAT_ADDER);
                u_count++;
            }
        }

        if (strcmp(mne, "F_SCL") == 0) {
            // if the scale-by-2^k circuit isn't there yet, write the info
            if ((find_opc("F_SCL") == -1) && (find_opc("SF_SCL") == -1)) {
                printf(MSG_INFO_FLOAT_SCL);
                u_count++;
            }
        }

        if (strcmp(mne, "SF_SCL") == 0) {
            // if the scale-by-2^k circuit isn't there yet, write the info
            if ((find_opc("F_SCL") == -1) && (find_opc("SF_SCL") == -1)) {
                printf(MSG_INFO_FLOAT_SCL);
                u_count++;
            }
        }

        if (strcmp(mne, "XPO") == 0) {
            // if the exponent-extract circuit isn't there yet, write the info
            if ((find_opc("XPO") == -1) && (find_opc("XPO_M") == -1)) {
                printf(MSG_INFO_FLOAT_XPO);
                u_count++;
            }
        }

        if (strcmp(mne, "XPO_M") == 0) {
            // if the exponent-extract circuit isn't there yet, write the info
            if ((find_opc("XPO") == -1) && (find_opc("XPO_M") == -1)) {
                printf(MSG_INFO_FLOAT_XPO);
                u_count++;
            }
        }

        // no message for   LOD_V
        // no message for P_LOD_V
        // no message for   SET_V

        if (strcmp(mne, "ADD_V") == 0) {
            // if the integer adder circuit isn't there yet, write the info
            if ((find_opc("ADD") == -1) && (find_opc("S_ADD") == -1) && (find_opc("ADD_V") == -1) &&
                (find_opc("INC") == -1) && (find_opc("P_INC") == -1)) {
                printf(MSG_INFO_INT_ADDER);
                u_count++;
            }
        }

        if (strcmp(mne, "F_ADD_V") == 0) {
            // if the float adder circuit isn't there yet, write the info
            if ((find_opc("F_ADD") == -1) && (find_opc("SF_ADD") == -1) &&
                (find_opc("F_ADD_V") == -1) && (find_opc("F_SU1") == -1) &&
                (find_opc("F_SU2") == -1) && (find_opc("SF_SU1") == -1) &&
                (find_opc("SF_SU2") == -1)) {
                printf(MSG_INFO_FLOAT_ADDER);
                u_count++;
            }
        }

        if (strcmp(mne, "MLT_V") == 0) {
            // if the integer multiplier circuit isn't there yet, write the info
            if ((find_opc("MLT") == -1) && (find_opc("S_MLT") == -1) && (find_opc("MLT_V") == -1) &&
                (find_opc("MLH") == -1) && (find_opc("S_MLH") == -1)) {
                printf(MSG_INFO_INT_MULT);
                u_count++;
            }
        }

        if (strcmp(mne, "F_MLT_V") == 0) {
            // if the float-point multiplier circuit isn't there yet, write the info
            if ((find_opc("F_MLT") == -1) && (find_opc("SF_MLT") == -1) &&
                (find_opc("F_MLT_V") == -1)) {
                printf(MSG_INFO_FLOAT_MULT);
                u_count++;
            }
        }

        // --------------------------------------------------------------------
        // then register the new opcode ---------------------------------------
        // --------------------------------------------------------------------

        snprintf(m_name[m_count], sizeof(m_name[0]), "%s", mne);
        m_count++; // a mnemonic of the ISA: it fits
    }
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