// ----------------------------------------------------------------------------
// asmcomp's first pass: the scanner's actions and its data-word table ---------
// ----------------------------------------------------------------------------
// (it was the appcomp program: eval.c and variaveis.c). pass1.l calls these;
// the result is <folder of the .asm>/app_log.txt, read by the second pass.

// global includes
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

// local includes
#include "../Headers/pass1.h"
#include "../Headers/messages.h"
#include "../Headers/output.h"
#include "../../common/xstr.h"
#include "../../common/asm_share.h"

// ----------------------------------------------------------------------------
// the data-word table --------------------------------------------------------
// ----------------------------------------------------------------------------

static int v_count = 0;
static int v_cap = 0;
static char **v_name = NULL; // names of any length (NULL: an array's later words)

static void var_grow(int needed) {
    if (needed <= v_cap) {
        return;
    }
    int new_cap = v_cap ? v_cap : 256;
    while (new_cap < needed) {
        new_cap *= 2;
    }

    v_name = xrealloc(v_name, (size_t)new_cap * sizeof(*v_name));
    memset(v_name + v_cap, 0, (size_t)(new_cap - v_cap) * sizeof(*v_name));
    v_cap = new_cap;
}

// #arrayo <name> <type> <size> <base> <offset>: <name> has no words of its
// own, it starts at word <offset> of the array <base> (cmmcomp's __ovl: the
// local arrays of functions that never run at the same time, #234)
static int al_count = 0;
static char **al_name = NULL;
static int *al_addr = NULL;

// the index of a variable already in the table, or -1
static int var_find(char *val) {
    for (int i = 0; i < al_count; i++) {
        if (strcmp(val, al_name[i]) == 0) {
            return al_addr[i];
        }
    }
    for (int i = 0; i < v_count; i++) {
        if (v_name[i] && strcmp(val, v_name[i]) == 0) {
            return i;
        }
    }
    return -1;
}

// #SHARE <name> <home>: <name> has no word of its own, it uses <home>'s
// (asm_share, in Compilers/common, decides which variables can)
static int sh_count = 0;
static char **sh_name = NULL;
static char **sh_home = NULL;

static char *var_home(char *va) {
    for (int i = 0; i < sh_count; i++) {
        if (strcmp(va, sh_name[i]) == 0) {
            return sh_home[i];
        }
    }
    return va;
}

// records that va shares home's word
static void var_share(char *va, char *home) {
    sh_name = xrealloc(sh_name, (size_t)(sh_count + 1) * sizeof(*sh_name));
    sh_home = xrealloc(sh_home, (size_t)(sh_count + 1) * sizeof(*sh_home));
    sh_name[sh_count] = xstrdup(va);
    sh_home[sh_count] = xstrdup(home);
    sh_count++;
}

// adds a variable, or an array of `size` words
static void var_add(char *va, int size) {
    va = var_home(va); // a shared name takes its home's word

    if (var_find(va) == -1) {
        var_grow(v_count + (size > 0 ? size : 1)); // the name needs its row even for 0 words
        v_name[v_count] = xstrdup(va);
        v_count += size;
    }
}

// #arrayo: va takes the words of base from off on; base is an array declared
// before, and va ends inside it
static void var_alias(char *va, char *base, int size, int off) {
    int b = var_find(base);
    if (b < 0 || var_find(va) >= 0) {
        if (b < 0) {
            fatal(MSG_ERR_ARRAYO_BASE, va, base);
        }
        fatal(MSG_ERR_ARRAYO_TWICE, va);
    }
    int end = b + 1; // an array's later words have no name
    while (end < v_count && v_name[end] == NULL) {
        end++;
    }
    if (off < 0 || size < 1 || off + size > end - b) {
        fatal(MSG_ERR_ARRAYO_PAST, va, off, off + size - 1, base, end - b);
    }

    al_name = xrealloc(al_name, (size_t)(al_count + 1) * sizeof(*al_name));
    al_addr = xrealloc(al_addr, (size_t)(al_count + 1) * sizeof(*al_addr));
    al_name[al_count] = xstrdup(va);
    al_addr[al_count] = b + off;
    al_count++;
}

// ----------------------------------------------------------------------------
// the scanner's actions ------------------------------------------------------
// ----------------------------------------------------------------------------

static int tam_arr;     // array size
static char *name_base; // #arrayo: the array it lives in
static int arrd_left;   // #arrayd: values still to come
static char *name_arr;  // name of the array currently being read
static char *name_sh;   // name of the #SHARE variable currently being read

// the copy of s in *keep, replacing the one it had
static void keep_name(char **keep, const char *s) {
    free(*keep);
    *keep = xstrdup(s);
}

static int n_ins = 0;  // number of instructions
static int state = 0;  // scanner state
static int max_io = 0; // the largest port or link number (an operand, #NUIOIN/#NUIOOU - 1)

static FILE *f_log; // app_log.txt

// runs before the scanner; name is the processor's (the .asm's file name)
void p1_init(const char *dir, const char *name) {
    char file[1001];
    snprintf(file, sizeof(file), "%s/app_log.txt", dir);

    f_log = fopen(file, "w");

    if (f_log == NULL) {
        fatal(MSG_ERR_CANT_CREATE_LOG, dir);
    }

    fprintf(f_log, "prname %s\n", name);
}

// a directive: the next operand is its argument
void p1_direct(int next_state) {
    state = next_state;
}

// #ITRAD: the current instruction is the interrupt point
void p1_itrad(void) {
    fprintf(f_log, "itr_addr %d\n", n_ins);
    printf(MSG_INFO_ITR_HANDLING);
}

// #TOAQUI: the hardware compares the PC against this instruction and pulses
// the cheguei pin
void p1_toaqui(void) {
    fprintf(f_log, "toaqui_addr %d\n", n_ins);
}

// an opcode; next_state says what its operand is:
// 0 : no operand (the instruction counts already)
// 18: a data-memory address
// 19: an instruction-memory address
void p1_opcode(int next_state) {
    state = next_state;

    if (state == 0) {
        n_ins++;
    }
}

// a division (kind 1 integer, 2 float): a program with both has one array for
// the two, and the second pass checks its F_DIV for the integer's words (#151)
static int has_idiv = 0, has_fdiv = 0;

void p1_divop(int next_state, int kind) {
    if (kind == 1) {
        has_idiv = 1;
    } else {
        has_fdiv = 1;
    }
    p1_opcode(next_state);
}

// a port or link number: the operand field has to hold the largest one
// (eval_init sizes NBOPER with it, and io_ctrl reads the port from it)
static void io_num(int k) {
    if (k > max_io) {
        max_io = k;
    }
}

// an operand. In state 0 no instruction or directive waits for one, so the
// word is a mnemonic that is not in the instruction set (P_XPO_M, a typo)
// or an operand too many: the scanner reads both as an operand, and
// dropping it would run a different program than the one written
void p1_opernd(char *va, int line) {
    switch (state) {
    case 0:
        fatal(MSG_ERR_UNKNOWN_WORD, line, va); // nothing waits for an operand
    case 1:
        state = 0;
        break; // #PRNAME: the compilers' copy of the name; the file's wins
    case 2:
        fprintf(f_log, "nubits %s\n", va);
        state = 0;
        break; // ALU word width (bits)
    case 3:
        fprintf(f_log, "nbmant %s\n", va);
        state = 0;
        break; // mantissa width (bits)
    case 4:
        fprintf(f_log, "nbexpo %s\n", va);
        state = 0;
        break; // exponent width (bits)
    case 25:
        fprintf(f_log, "fround %s\n", va);
        state = 0;
        break; // float rounding level
    case 26:
        keep_name(&name_sh, va);
        state = 27;
        break; // #SHARE: the name
    case 27:
        var_share(name_sh, va);
        state = 0;
        break; // #SHARE: the home it uses
    case 28:
        if (!isdigit((unsigned char)va[0]) && va[0] != '-' && va[0] != '+') {
            var_add(va, 1); // LDI/STI <array>: a data operand
        }
        n_ins++;
        state = 0;
        break; // LDI/STI <number>: raw base, no data word
    case 11:
        keep_name(&name_arr, va);
        state = 12;
        break; // found an array without initialization
    case 12:
        state = 13;
        break; // its data type (not needed here)
    case 13:
        var_add(name_arr, atoi(va));
        state = 0;
        break; // declare array without initialization
    case 14:
        keep_name(&name_arr, va);
        state = 15;
        break; // found an array with initialization
    case 15:
        state = 16;
        break; // its data type (not needed here)
    case 16:
        tam_arr = atoi(va);
        state = 17;
        break; // the file-initialized array's size
    case 17:
        var_add(name_arr, tam_arr);
        state = 0;
        break; // its words
    case 31:
        keep_name(&name_arr, va);
        state = 32;
        break; // #arrayd: the name
    case 32:
        state = 33;
        break; // its data type (not needed here)
    case 33:
        var_add(name_arr, atoi(va));
        state = 34;
        break; // its words
    case 34:
        arrd_left = atoi(va);
        state = arrd_left ? 35 : 0;
        break; // how many values follow
    case 35:
        if (--arrd_left == 0) {
            state = 0;
        }
        break; // a value (written by the second pass)
    case 18:
        var_add(va, 1);
        n_ins++;
        state = 0;
        break; // ALU operations
    case 19:
        n_ins++;
        state = 0;
        break; // jump operations
    case 20:
        io_num(atoi(va));
        n_ins++;
        state = 0;
        break; // input operations (INN, TOM, CAD: a port or link number)
    case 21:
        io_num(atoi(va));
        n_ins++;
        state = 0;
        break; // output operations
    case 29:
        io_num(atoi(va) - 1);
        state = 0;
        break; // #NUIOIN / #NUIOOU: the highest port
    case 36:
        state = 0;
        break; // a directive the second pass reads (#NDSTAC, #LKSYNC, ...)
    case 37:
        keep_name(&name_arr, va);
        state = 38;
        break; // #arrayo: the name
    case 38:
        state = 39;
        break; // its data type (not needed here)
    case 39:
        tam_arr = atoi(va);
        state = 40;
        break; // its words
    case 40:
        keep_name(&name_base, va);
        state = 41;
        break; // the array it lives in
    case 41:
        var_alias(name_arr, name_base, tam_arr, atoi(va));
        state = 0;
        break; // from which of its words
    case 22:
        state = 23;
        break; // prepare constant offset
    case 23:
        n_ins++;
        state = 0;
        break; // instr with constant offset
    case 24: { // LEA <name>: target + synthetic addr-of constant
        var_add(va, 1);
        char syn[600];
        snprintf(syn, sizeof(syn), "__addr_%s", va);
        var_add(syn, 1);
        n_ins++;
        state = 0;
        break;
    }
    }
}

// a label: its address
void p1_label(char *va) {
    fprintf(f_log, "%s %d\n", va, n_ins);
}

// runs after the scanner
void p1_finish(void) {
    fprintf(f_log, "n_ins %d\n", n_ins);
    fprintf(f_log, "n_dat %d\n", v_count);
    fprintf(f_log, "max_io %d\n", max_io);
    out_close(f_log, "app_log.txt");

    asm_div_program(has_idiv, has_fdiv); // the words the second pass wants after each division

    // no minimum here: a program with 2 or fewer data words (a button-to-LED
    // loop) is valid, and the second pass pads the data memory to the 2 words
    // the hardware needs (eval_init)

    printf(MSG_INFO_INS_VAR_FOUND, n_ins, v_count);
}
