// ----------------------------------------------------------------------------
// routines for generating the memories' .mif files ... -----------------------
// as the lexer scans the .asm ------------------------------------------------
// ----------------------------------------------------------------------------

#define NBITS_OPC                                                                                  \
    7 // must match NBOPCO in SAPHO/processor.sv and core.sv (instr_dec.sv holds it to 7)

// global includes
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <limits.h>

// local includes
#include "../Headers/t2t.h"
#include "../Headers/hdl.h"
#include "../Headers/eval.h"
#include "../Headers/array.h"
#include "../Headers/labels.h"
#include "../Headers/opcodes.h"
#include "../Headers/variaveis.h"
#include "../Headers/simulacao.h"
#include "../Headers/messages.h"
#include "../Headers/output.h"
#include "../../common/exe_dir.h"
#include "../../common/ck_step.h"
#include "../../common/asm_share.h"
#include "../../common/xstr.h"

// ----------------------------------------------------------------------------
// global variable definitions ------------------------------------------------
// ----------------------------------------------------------------------------

// directories used to access the files (the command line's, any length)
char *proc_dir = ""; // processor directory
char *temp_dir = ""; // Tmp folder directory
char *hdl_dir = "";  // HDL folder directory
char *mac_dir = "";  // Macros folder directory

// stores the directive values
char *prname = ""; // processor name
// Defaults: the one set shared with cmmcomp, cppcomp and the HDL (audit 1.7).
// They only apply to a directive the program did not write; every C+- fixture
// writes NUBITS/NBMANT/NBEXPO and the stack depths, and cppcomp emits all of
// them, so what used to live here (23/16/6, a second float format) was reached
// by nobody and agreed with nothing.
int nubits = 32;    // ALU word width (bits) = nbmant + nbexpo + 1
int nbmant = 23;    // mantissa width (bits)
int nbexpo = 8;     // exponent width (bits)
int ddepth = 128;   // data stack depth
int sdepth = 128;   // subroutine stack depth
int ddepth_set = 0; // #NDSTAC was in the .asm (else the depth is worked out, main)
int sdepth_set = 0; // #SDEPTH was in the .asm
int nuioin = 1;     // number of input ports
int nuioou = 1;     // number of output ports
int nugain = 128;   // division constant (norm(); a power of two, checked in eval_finish)
int fftsiz = 3;     // FFT size (bits)
int fround = 0;     // float rounding level (0 legacy, 1 truncation + saturation, 2 nearest even)
int pipe_opts = 0;  // pipeline options (#PIPELN, #237, #240), added up: 1 short jump test and read
                    // index, 2 two-cycle MLT, 4 two-cycle normaliser
int ck_step = 1;    // clocks a step (#CKSTEP, #270): 1, or 3 to 16

// ----------------------------------------------------------------------------
// local variables ------------------------------------------------------------
// ----------------------------------------------------------------------------

FILE *f_data, *f_instr; // .mif of the data and instruction memories

// state variables
int state = 0;         // tracks the compiler state
char opc_name[64];     // stores the current opcode name (a mnemonic of the ISA)
static char *off_base; // the name a constant offset is added to (LOD_V x 4: x)
static int *lea_addr;  // the data words whose address the program takes (LEA)
static int n_lea;
int opc_idx;            // stores the current opcode index
int arr_typ;            // stores the array type
int arr_tam;            // stores the array size
static char *arrd_nm;   // #arrayd: the array's name
static char *arro_nm;   // #arrayo: the array's name
static char *arro_base; // #arrayo: the array whose words it takes
static char *sh_var;    // stores the name of the #SHARE being read

// the copy of s in *keep, replacing the one it had
static void keep_name(char **keep, const char *s) {
    free(*keep);
    *keep = xstrdup(s);
}

// helper variables
int n_ins = 0;      // number of instructions added
int n_dat = 0;      // number of variables added (padded to the 2-word minimum)
int n_dat_used = 0; // number of variables the program actually has

// the ports INN and OUT name (#177). A table grows to the highest port, and
// eval_finish holds that port to #NUIOIN / #NUIOOU: at the end of the file,
// so that a directive written after the instruction counts too
typedef struct {
    char *used;  // used[k]: an instruction names port k
    int cap;     // the table's size
    int max;     // the highest port named, -1 with none
    char mn[64]; // the instruction that named it (as opc_name)
} ports;
static ports p_in = {NULL, 0, -1, ""}, p_out = {NULL, 0, -1, ""};
int itr_addr = 0;    // interrupt address (#PRACA)
int toaqui_addr = 0; // #TOAQUI marker address (cheguei pin trigger)
int nbopr;           // number of operand bits

// ----------------------------------------------------------------------------
// helper functions -----------------------------------------------------------
// ----------------------------------------------------------------------------

// the folder of the program's source, where the user's own files live (the
// files that initialize arrays, the simulation inputs input_N.txt and
// cade_k.txt): the compilers write it to prog_log.txt as "srcdir <path>" (the
// rest of the line, so a path with spaces holds); without it, the output folder
const char *src_dir(void) {
    static char *dir = NULL;
    if (dir) {
        return dir;
    }

    char *path = xasprintf("%s/prog_log.txt", temp_dir);
    FILE *input = fopen(path, "r");
    free(path);
    if (input != NULL) {
        char *linha;
        while (!dir && (linha = xgetline(input)) != NULL) {
            if (strncmp(linha, "srcdir ", 7) == 0) {
                dir = xstrdup(linha + 7);
            }
            free(linha);
        }
        fclose(input);
    }
    if (!dir) {
        dir = xstrdup(temp_dir);
    }
    return dir;
}

// the same folder as the generated testbench names it: relative to the
// output folder, where the simulation runs ("." when the output is the
// default, the source's own folder); absolute only across drives
const char *src_rel(void) {
    static char *rel = NULL;
    if (!rel) {
        rel = rel_path(proc_dir, src_dir());
    }
    return rel;
}

// fetches a parameter from the log file: the word after "<var> " on its line,
// in a block the caller frees, or NULL when no line has it
char *eval_get(char *fname, char *var) {
    // open the log file
    char *path = xasprintf("%s/%s", temp_dir, fname);
    FILE *input = fopen(path, "r");
    if (input == NULL) {
        fatal(MSG_ERR_FILE_WHERE, path);
    }
    free(path);

    char *linha, *val = NULL;
    while (!val && (linha = xgetline(input)) != NULL) {
        size_t n = strlen(linha) + 1; // no word is longer than its line
        char *nome = xrealloc(NULL, n), *v = xrealloc(NULL, n);
        if (sscanf(linha, "%s %s", nome, v) == 2 && strcmp(nome, var) == 0) {
            val = v;
        } else {
            free(v);
        }
        free(nome);
        free(linha);
    }

    fclose(input);
    return val;
}

// the same, read as an int into *x; returns whether the line was there
static int eval_get_int(char *fname, char *var, int *x) {
    char *v = eval_get(fname, var);
    if (!v) {
        return 0;
    }
    *x = atoi(v);
    free(v);
    return 1;
}

// registers an ALU instruction
// adds the variable to data memory
// finally, places the instruction in instruction memory
void instr_ula(char *va, int is_const) {
    // #SHARE: va may live in another name's word (its home)
    char *home = var_home(va);

    // if it's the first time the var shows up, register it
    if (var_find(home) == -1) {
        var_add(home, is_const); // adds the variable to the table
        int type =
            sim_regi(home); // registers the variable in the simulator (if it belongs to the user)

        // if it's a float variable, initialize with zero
        if (!is_const && type > 1) {
            fprintf(f_data, "%s\n",
                    itob(f2mf("0.0", NULL), nubits)); // adds variable to data memory
        } else {
            fprintf(f_data, "%s\n", itob(var_val(home), nubits)); // adds variable to data memory
        }
    }

    // a shared name is still shown on its own in the waveform, at its home's
    // address, and follows only the instructions that write it (hdl.c)
    if (home != va && !sim_has(va)) {
        sim_regi_at(va, var_find(home));
    }
    // INC and P_INC write their word a cycle later, while the next instruction runs (#203)
    if (var_shared(va) && (strcmp(opc_name, "SET") == 0 || strcmp(opc_name, "SET_P") == 0)) {
        sim_store(va, 0);
    }
    if (var_shared(va) && (strcmp(opc_name, "INC") == 0 || strcmp(opc_name, "P_INC") == 0)) {
        sim_store(va, 1);
    }
    // STI <array>: an #arrayo's mirror follows the stores into it (hdl.c)
    if (asm_writes_data(opc_name)) {
        sim_store_arr(va);
    }

    // write the new instruction
    fprintf(f_instr, "%s%s\n", itob(opc_idx, NBITS_OPC), itob(var_find(home), nbopr));
    // also register it in the simulation translator
    sim_add(opc_name, va);
}

// registers jump instructions
void instr_salto(char *va) {
    // write the new instruction
    fprintf(f_instr, "%s%s\n", itob(opc_idx, NBITS_OPC), itob(lab_find(va), nbopr));
    // also register it in the simulation translator
    sim_add(opc_name, va);
}

// links to partner processors (docs/design/toma-and-cade-links.md): which links the
// program uses, and which it declared on my clock (#LKSYNC); hdl.c builds
// only those
#define MAX_LINKS 1024
static char l_tom[MAX_LINKS], l_cad[MAX_LINKS], l_sync[MAX_LINKS];
static int n_link = 0; // highest link number used + 1

int lnk_count() {
    return n_link;
}
int lnk_tom(int k) {
    return k >= 0 && k < MAX_LINKS && l_tom[k];
}
int lnk_cad(int k) {
    return k >= 0 && k < MAX_LINKS && l_cad[k];
}
int lnk_sync(int k) {
    return k >= 0 && k < MAX_LINKS && l_sync[k];
}

// the link number of TOM / CAD, or of #LKSYNC: a non-negative integer that
// fits the operand field (and the table)
static int link_num(const char *what, const char *va) {
    int lim = MAX_LINKS - 1;
    if (nbopr < 31 && (1 << nbopr) - 1 < lim) {
        lim = (1 << nbopr) - 1;
    }
    char *end;
    long k = strtol(va, &end, 10);
    if (*va == '\0' || *end != '\0' || k < 0 || k > lim) {
        fatal(MSG_ERR_LINK_NUM, what, lim, va);
    }
    return (int)k;
}

// TOM k / CAD k: the operand is the link number
void instr_link(char *va) {
    int k = link_num(opc_name, va);
    // TMB and CDB (#262) use the link's T and C as TOM and CAD do
    if (strcmp(opc_name, "TOM") == 0 || strcmp(opc_name, "TMB") == 0) {
        l_tom[k] = 1;
    } else {
        l_cad[k] = 1;
    }
    if (k + 1 > n_link) {
        n_link = k + 1;
    }

    // write the new instruction
    fprintf(f_instr, "%s%s\n", itob(opc_idx, NBITS_OPC), itob(k, nbopr));
    // also register it in the simulation translator
    sim_add(opc_name, va);
}

// the port of an INN or an OUT: a non-negative integer that fits the operand
// field (the first pass sized the field to hold it: pass1.c, io_num), marked
// in its table
static int port_num(ports *p, const char *va) {
    long lim = nbopr < 31 ? (1L << nbopr) - 1 : INT_MAX - 1;
    char *end;
    long k = strtol(va, &end, 10);
    if (*va == '\0' || *end != '\0' || k < 0 || k > lim) {
        fatal(MSG_ERR_PORT_NUM, opc_name, va);
    }

    if (k >= p->cap) {
        int cap = (int)k + 1;
        p->used = xrealloc(p->used, cap);
        memset(p->used + p->cap, 0, cap - p->cap);
        p->cap = cap;
    }
    p->used[k] = 1;
    if (k > p->max) {
        p->max = (int)k;
        snprintf(p->mn, sizeof(p->mn), "%s", opc_name);
    }
    return (int)k;
}

// registers input instructions
void instr_inn(char *va) {
    int k = port_num(&p_in, va);
    // write the new instruction
    fprintf(f_instr, "%s%s\n", itob(opc_idx, NBITS_OPC), itob(k, nbopr));
    // register it in the simulation translator
    sim_add(opc_name, va);
}

// registers output instructions
void instr_out(char *va) {
    int k = port_num(&p_out, va);
    // write the new instruction
    fprintf(f_instr, "%s%s\n", itob(opc_idx, NBITS_OPC), itob(k, nbopr));
    // also register it in the simulation translator
    sim_add(opc_name, va);
}

// registers array declarations
void instr_arr(char *va) {
    var_add(va, 0); // adds the array to the table
    sim_regi_arr(va, var_find(va),
                 0); // registers the array in the simulator (looks up info in prog_log.txt)
}

// #arrayo <name> <type> <size> <base> <offset>: an array with no words of its
// own, from word <offset> of <base> on (cmmcomp's __ovl, #234); the first
// pass checked it. The data memory gets nothing: the words are base's
static void instr_arro(char *va, char *base, int off) {
    int addr = var_find(base) + off;
    var_alias(va, addr);
    sim_regi_arr(va, addr, 1);
    sim_arr_follow(base); // a global holding it shows only its own writes too (#236)
}

// LEA <name>: load-effective-address pseudo-instruction
// resolves <name> to its data-memory address, materialises that address as a
// numeric constant cell, then emits a plain LOD pointing to that cell. The
// callee at runtime gets the array's base as a value in the accumulator and
// dereferences it with LDI 0 / STI 0 (a raw base, see instr_ind). opc_idx must
// already be LOD's (P_LOD's for P_LEA, #242) by the time this is called (set
// by eval_opcode("LEA", ...)).
void instr_lea(char *va) {
    int addr = var_find(va);
    if (addr == -1) {
        // address-taken-only variable (e.g. `int v; f(&v);` where v is never
        // read/written by name): allocate it now exactly as instr_ula would —
        // table entry + a zero-initialised data cell (asmcomp is single-pass,
        // so the cell must be appended to the .mif in first-seen order).
        var_add(va, 0);
        int type = sim_regi(va);
        if (type > 1) {
            fprintf(f_data, "%s\n", itob(f2mf("0.0", NULL), nubits)); // float
        } else {
            fprintf(f_data, "%s\n", itob(0, nubits)); // int
        }
        addr = var_find(va);
    }
    // a pointer may reach this word (or the array that starts here): data_map.txt says so (#266)
    lea_addr = xrealloc(lea_addr, (size_t)(n_lea + 1) * sizeof(*lea_addr));
    lea_addr[n_lea++] = addr;

    // materialise &va as a constant cell named "__addr_<va>". using a name
    // distinct from any plain integer literal avoids the dedup collision
    // that the literal "<addr>" would have with a later LOD <addr>, which
    // would make the two passes disagree on n_dat.
    char syn[600];
    snprintf(syn, sizeof(syn), "__addr_%s", va);
    if (var_find(syn) == -1) {
        var_add_with_val(syn, addr); // value = address of va
        sim_regi(syn);               // pass through the sim registry, harmless if not a user var
        fprintf(f_data, "%s\n", itob(addr, nubits)); // emit the constant value into the data .mif
    }
    // emit LOD <syn> (opc_idx is already LOD's, set by eval_opcode("LEA",...))
    fprintf(f_instr, "%s%s\n", itob(opc_idx, NBITS_OPC), itob(var_find(syn), nbopr));
    sim_add(opc_name, va); // log "LEA va" in the trace
}

static int *ptr_ins; // the instructions that reach the memory through a raw base
static int n_ptr;
static int *oft_ins; // the instructions with a constant offset (LDI_V x 3), and x's address
static int *oft_base;
static int n_oft;
extern int sim_n_opc; // instructions so far (simulacao.c)

// LDI / ILI / STI / ISI <name | number>: a name is an array base, resolved like
// any data operand; a number is the raw base address itself, written straight
// into the operand field with no data word behind it. The hardware adds the
// base to the acc (LDI) or to the stack top (STI), so LDI 0 reads mem[acc] and
// LDI 3 reads mem[acc + 3]: how a pointer is dereferenced.
void instr_ind(char *va, int is_const) {
    if (is_const == 0) {
        instr_ula(va, 0);
        return;
    }
    if (is_const != 1) {
        fatal(MSG_ERR_IND_BASE_INT, opc_name, va);
    }

    // the instruction memory does not say that this base is a number and not
    // an array's address: data_map.txt does (#266)
    ptr_ins = xrealloc(ptr_ins, (size_t)(n_ptr + 1) * sizeof(*ptr_ins));
    ptr_ins[n_ptr++] = sim_n_opc;

    fprintf(f_instr, "%s%s\n", itob(opc_idx, NBITS_OPC), itob(atoi(va), nbopr));
    sim_add(opc_name, va);
}

// generates an instruction with address off_base + va (pseudo instruction)
void instr_oft(char *va) {
    // the operand is x's address plus the offset, which may be past x's last
    // word (LDI_V x 3 with an index from -3 up): data_map.txt keeps x (#266)
    oft_ins = xrealloc(oft_ins, (size_t)(n_oft + 1) * sizeof(*oft_ins));
    oft_base = xrealloc(oft_base, (size_t)(n_oft + 1) * sizeof(*oft_base));
    oft_ins[n_oft] = sim_n_opc;
    oft_base[n_oft] = var_find(off_base);
    n_oft++;

    // write the new instruction
    fprintf(f_instr, "%s%s\n", itob(opc_idx, NBITS_OPC),
            itob(var_find(off_base) + atoi(va), nbopr));
    // SET_V / STI_V <array> k: an #arrayo's mirror follows the stores into it (hdl.c)
    if (asm_writes_data(opc_name)) {
        sim_store_arr(off_base);
    }

    // also register it in the simulation translator
    char *both = xasprintf("%s %s", off_base, va);
    sim_add(opc_name, both);
    free(both);
}

// ----------------------------------------------------------------------------
// global functions -----------------------------------------------------------
// ----------------------------------------------------------------------------

// number of instructions the compiler wrote (the size of the PC-to-source
// table); 0 for an .asm written by hand, which has no prog_log.txt
int get_n_ins() {
    char path[2048];
    snprintf(path, sizeof(path), "%s/prog_log.txt", temp_dir);
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return 0;
    }
    fclose(f);

    int n = 0;
    eval_get_int("prog_log.txt", "num_ins", &n);

    return n;
}

int inn_used(int i) {
    return i >= 0 && i < p_in.cap && p_in.used[i];
} // tells whether input port  i was used
int out_used(int i) {
    return i >= 0 && i < p_out.cap && p_out.used[i];
} // tells whether output port i was used

// ----------------------------------------------------------------------------
// lexer evolution functions --------------------------------------------------
// ----------------------------------------------------------------------------

// runs before the lexer starts
void eval_init(int clk, int clk_n) {
    // reset used I/O indices -------------------------------------------------

    if (p_in.cap) {
        memset(p_in.used, 0, p_in.cap);
    }
    if (p_out.cap) {
        memset(p_out.used, 0, p_out.cap);
    }
    p_in.max = p_out.max = -1;

    // pull parameters from app_log.txt ---------------------------------------

    char *name = eval_get("app_log.txt", "prname"); // processor name
    if (name) {
        prname = name;
    }
    eval_get_int("app_log.txt", "n_ins", &n_ins); // number of instructions added
    eval_get_int("app_log.txt", "n_dat", &n_dat); // number of variables added

    // a program with no instruction makes no processor (and its memory's
    // address width, log2 of the size, would be undefined)
    if (n_ins < 1) {
        fatal(MSG_ERR_NO_INSTRUCTIONS);
    }
    // nor does one instruction: the instruction memory's address is
    // $clog2(MINSTS) bits (processor.sv), 0 for one word, and core.sv's
    // operand[MINSTW-1:0] would not elaborate (#190). Unlike the data memory
    // it is not padded: no program the compilers write has one instruction
    // (each starts with a NOP at 0), so only a hand-written .asm gets here,
    // and a padding word would disagree with the waveform's tables
    if (n_ins < 2) {
        fatal(MSG_ERR_ONE_INSTRUCTION);
    }

    // A data memory needs at least 2 words: its address is $clog2(MDATAS)
    // bits wide (processor.sv), and 1 word would make that 0 bits -- a [-1:0]
    // bus the simulators and synthesis refuse. A program that uses fewer (a
    // button-to-LED loop uses 2, `out(0, in(0))` none) gets the memory padded
    // with zero words the program never addresses; eval_finish writes them.
    n_dat_used = n_dat;
    if (n_dat < 2) {
        n_dat = 2;
    }
    // the widths a program left out keep their defaults (32/23/8, above)
    eval_get_int("app_log.txt", "nubits", &nubits); // ALU word width (bits)
    // the words are built in 64 bits (itob, word_of): the width stops there
    if (nubits > 64) {
        fatal(MSG_ERR_NUBITS_WIDE, nubits);
    }
    eval_get_int("app_log.txt", "nbmant", &nbmant); // mantissa width (bits)
    eval_get_int("app_log.txt", "nbexpo", &nbexpo); // exponent width (bits)

    // float rounding level: needed before the first constant is encoded (f2mf)
    eval_get_int("app_log.txt", "fround", &fround);

    // if there's an interrupt, pull its address
    eval_get_int("app_log.txt", "itr_addr", &itr_addr); // interrupt address

    // if there's a #TOAQUI marker, pull its address
    eval_get_int("app_log.txt", "toaqui_addr", &toaqui_addr); // cheguei marker address

    lab_reg(); // register labels found in app_log.txt

    // determine the number of address bits for the operand (after the mnemonic)
    // depends on whichever is larger, data or instruction memory, and has to
    // hold the largest port or link number too (INN/OUT/TOM/CAD k): a program
    // with few words and a high port had its port number cut ---------------

    nbopr = (n_ins > n_dat) ? ceil(log2(n_ins)) : ceil(log2(n_dat));
    int max_io;
    if (eval_get_int("app_log.txt", "max_io", &max_io)) {
        for (int m = max_io; (m >> nbopr) != 0;) {
            nbopr++;
        }
    }

    // open the .mif files ----------------------------------------------------

    char *aux;
    aux = xasprintf("%s/%s_data.mif", proc_dir, prname);
    f_data = out_open(aux);
    free(aux);
    aux = xasprintf("%s/%s_inst.mif", proc_dir, prname);
    f_instr = out_open(aux);
    free(aux);

    // initialize routines for iverilog simulation ----------------------------

    sim_init(clk, clk_n);
}

// runs when a directive is found
void eval_direct(int next_state) {
    // moves to the state that picks up the directive's specific argument
    state = next_state;
}

// a division takes as many words as its divider has stages, `<div> x; NOP...;
// <read>` (Compilers/common asm_divseq writes the sequence, asm_div_words
// says how long): its last word must be its read, and the ones between hold a
// NOP or an instruction the divider lets run there (asm_div_slot: no jump, no
// link, no division; asm_divslot moves a SET or a PSH in, #113)
static int div_left = 0;           // words of the sequence still expected
static int div_len = 0;            // words of the whole sequence
static char div_op[16], div_rd[8]; // the division, and the read it ends with

// INC k writes k + 1 the cycle after its decode, on the data memory's one
// write port, at the address it kept (core.sv, g_inc_wr): the instruction right
// after it must not write a data word, and must not name k, whose read would
// leave on the edge that writes it (#203)
static int inc_left = 0; // 2: the INC's operand comes next; 1: the next instruction
static int inc_chk = 0;  // 1: the next instruction's operand must not be k
static char inc_mn[8], inc_var[64], inc_next[16];

static void inc_seq(const char *mn) {
    inc_chk = 0;
    if (inc_left == 1) {
        if (asm_writes_data(mn)) {
            fatal(MSG_ERR_INC_WRITE, inc_mn, inc_var, mn);
        }
        snprintf(inc_next, sizeof(inc_next), "%s", mn);
        inc_left = 0;
        inc_chk = 1;
    }
    if (strcmp(mn, "INC") == 0 || strcmp(mn, "P_INC") == 0) {
        snprintf(inc_mn, sizeof(inc_mn), "%s", mn);
        inc_left = 2;
    }
}

static void div_seq(const char *mn) {
    if (div_left > 0) {
        if (div_left > 1 && !asm_div_slot(mn)) {
            fatal(MSG_ERR_DIV_SLOT, mn, div_op);
        }
        if (div_left == 1 && strcmp(mn, div_rd) != 0) {
            fatal(MSG_ERR_DIV_SEQ, div_op, div_len, div_rd, mn);
        }
        div_left--;
        return;
    }
    const char *rd = asm_div_read(mn);
    if (rd) {
        snprintf(div_op, sizeof(div_op), "%s", mn);
        snprintf(div_rd, sizeof(div_rd), "%s", rd);
        div_len = asm_div_words(mn);
        div_left = div_len - 1;
    }
}

// runs when a new opcode is found
void eval_opcode(int op, int next_state, char *text, char *nome) {
    div_seq(text); // a division must be followed by NOP and its read
    inc_seq(text); // nor may the word after an INC write or read its word

    opc_idx = op; // record the current opcode
    snprintf(opc_name, sizeof(opc_name), "%s",
             text); // the current opcode name, for the translation file (a mnemonic: it fits)

    // next state depends on the opcode type:
    // 0 : no operand
    // 18: operand is a data-memory address
    // 19: operand is an instruction-memory address
    // 20: operand is an input address
    // 21: operand is an output address
    // 22: operand is fixed indirect addressing (pseudo instruction)
    state = next_state;

    // no operand, so we can already write the instruction
    if (state == 0) {
        fprintf(f_instr, "%s%s\n", itob(op, NBITS_OPC), itob(0, nbopr));
        sim_add(opc_name, "");
    }
    // register the opcode
    opc_add(nome);
}

// runs when an operand is found
void eval_opernd(char *va, int is_const) {
    if (inc_left == 2) {
        snprintf(inc_var, sizeof(inc_var), "%s", va);
        inc_left = 1;
    } else if (inc_chk) {
        if (strcmp(va, inc_var) == 0) {
            fatal(MSG_ERR_INC_READ, inc_mn, inc_var, inc_next, va);
        }
        inc_chk = 0;
    }
    switch (state) {
    case 5:
        ddepth = atoi(va);
        ddepth_set = 1;
        state = 0;
        break; // data stack depth
    case 6:
        sdepth = atoi(va);
        sdepth_set = 1;
        state = 0;
        break; // instruction stack depth
    case 7:
        nuioin = atoi(va);
        state = 0;
        break; // number of input addresses
    case 8:
        nuioou = atoi(va);
        state = 0;
        break; // number of output addresses
    case 9:
        nugain = atoi(va);
        state = 0;
        break; // normalization value
    case 10:
        fftsiz = atoi(va);
        state = 0; // number of bits to reverse in the FFT
        if (fftsiz < 1 || fftsiz > 30) {
            fatal(MSG_ERR_FFTSIZ_RANGE, fftsiz);
        }
        break;
    case 11:
        instr_arr(va);
        state = 12;
        break; // found an array without initialization
    case 12:
        arr_typ = atoi(va);
        state = 13;
        break; // pick up the array type
    case 13:
        arr_add(atoi(va), arr_typ, "", f_data);
        state = 0;
        break; // declare array without initialization
    case 14:
        instr_arr(va);
        state = 15;
        break; // found an array with initialization
    case 15:
        arr_typ = atoi(va);
        state = 16;
        break; // pick up the array type
    case 16:
        arr_tam = atoi(va);
        state = 17;
        break; // pick up the file-initialized array size
    case 17:
        arr_add(arr_tam, arr_typ, va, f_data);
        state = 0;
        break; // fill memory with file values (zeros if no file)
    case 18:
        instr_ula(va, is_const);
        state = 0;
        break; // ALU operations
    case 19:
        instr_salto(va);
        state = 0;
        break; // jump operations
    case 20:
        instr_inn(va);
        state = 0;
        break; // input operations
    case 21:
        instr_out(va);
        state = 0;
        break; // output operations
    case 22:
        keep_name(&off_base, va);
        state = 23;
        break; // prepare constant offset
    case 23:
        instr_oft(va);
        state = 0;
        break; // instr with constant offset
    case 24:
        instr_lea(va);
        state = 0;
        break; // load-effective-address pseudo (LEA -> LOD <const>, P_LEA -> P_LOD <const>)
    case 25:
        fround = atoi(va);
        state = 0;
        break; // float rounding level
    case 42:
        pipe_opts = atoi(va);
        state = 0;
        break; // pipeline options (#237, #240)
    case 43:
        ck_step = atoi(va);
        state = 0;
        break; // clocks a step (#270)
    case 26:
        keep_name(&sh_var, va);
        state = 27;
        break; // #SHARE: the name
    case 27:
        var_share(sh_var, va);
        state = 0;
        break; // #SHARE: the home it uses
    case 28:
        instr_ind(va, is_const);
        state = 0;
        break; // indirect load/store: array name or raw base
    case 29:
        instr_link(va);
        state = 0;
        break; // TOM / CAD: the link number
    case 30:
        l_sync[link_num("#LKSYNC", va)] = 1;
        state = 0;
        break; // #LKSYNC k: link k on my clock
    case 31:
        instr_arr(va);
        keep_name(&arrd_nm, va);
        state = 32;
        break; // #arrayd: the name
    case 32:
        arr_typ = atoi(va);
        state = 33;
        break; // #arrayd: the type
    case 33:
        arr_tam = atoi(va);
        state = 34;
        break; // #arrayd: the size
    case 34:
        state = arrd_start(arrd_nm, arr_tam, arr_typ, atoi(va), f_data) ? 35 : 0;
        break; // #arrayd: how many values
    case 35:
        state = arrd_value(va, f_data) ? 35 : 0;
        break; // #arrayd: one value
    case 37:
        keep_name(&arro_nm, va);
        state = 38;
        break; // #arrayo: the name
    case 38:
        state = 39;
        break; // #arrayo: the type (prog_log.txt has it)
    case 39:
        state = 40;
        break; // #arrayo: the size (idem)
    case 40:
        keep_name(&arro_base, va);
        state = 41;
        break; // #arrayo: the array it lives in
    case 41:
        instr_arro(arro_nm, arro_base, atoi(va));
        state = 0;
        break; // #arrayo: from which word
    }
}

// runs after the lexer
// the float format has to fill the word, and the exponent has to reach the
// mantissa's own scale: with no hidden bit, 1.0 is 2^(NBMANT-1) x 2^-(NBMANT-1),
// and F_MLT forms e1 + e2 + NBMANT. NBMANT < 2^(NBEXPO-1) keeps both inside the
// NBEXPO-bit exponent. Called by f2mf (a float word in data memory) and by
// eval_finish (a float opcode); a program without float takes any NBMANT/NBEXPO.
// A word past 32 bits is for int only
void eval_fp_check() {
    if (nubits > 32) {
        fatal(MSG_ERR_NUBITS_FLOAT, nubits);
    }
    if (nubits != nbmant + nbexpo + 1) {
        fatal(MSG_ERR_FP_INCONSISTENT, nubits, nbmant, nbexpo, nbmant + nbexpo + 1);
    }
    if (nbexpo < 2 || (nbexpo <= 63 && nbmant >= (1LL << (nbexpo - 1)))) {
        fatal(MSG_ERR_FP_EXPO_SHORT, nbmant, nbexpo);
    }
}

// int, float, both or none: the units an opcode family brings
static const char *unit_kind(const char *op) {
    int i = opc_unit(op, 0), f = opc_unit(op, 1);
    return i && f ? MSG_WORD_INT_FLOAT : i ? MSG_WORD_INT : f ? MSG_WORD_FLOAT : MSG_WORD_NO;
}

static const char *depth_how(int how, const char *directive) {
    static char *set = NULL;
    if (how == ASM_DEPTH_WORKED) {
        return MSG_WORD_DEPTH_WORKED;
    }
    if (how == ASM_DEPTH_DEFAULT) {
        return MSG_WORD_DEPTH_DEFAULT;
    }
    free(set);
    set = xasprintf(MSG_WORD_DEPTH_SET, directive);
    return set;
}

void eval_summary(int d_how, int s_how) {
    printf(MSG_SUM_HEAD, prname);
    printf(MSG_SUM_WORD, nubits);
    if (opc_float()) {
        printf(MSG_SUM_FLOAT, nbmant, nbexpo);
    } else {
        printf(MSG_SUM_NO_FLOAT);
    }
    const char *dv = opc_unit("DIV", 0) || opc_unit("MOD", 0)
                         ? (opc_unit("DIV", 1) ? MSG_WORD_INT_FLOAT : MSG_WORD_INT)
                     : opc_unit("DIV", 1) ? MSG_WORD_FLOAT
                                          : MSG_WORD_NO;
    printf(MSG_SUM_UNITS, unit_kind("MLT"), dv);
    printf(MSG_SUM_DSTACK, ddepth, depth_how(d_how, "#NDSTAC"));
    printf(MSG_SUM_SSTACK, sdepth, depth_how(s_how, "#SDEPTH"));
    printf(MSG_SUM_MEMORY, n_ins, n_dat_used);
}

void eval_finish() {
    if (div_left > 0) {
        fatal(MSG_ERR_DIV_SEQ_END, div_op, div_rd);
    }

    // a port at or past #NUIOIN / #NUIOOU has no pin: the hardware would cut
    // its number to the bits of the highest port and answer on another (#177)
    if (p_in.max >= nuioin) {
        fatal(MSG_ERR_IN_PORT, p_in.mn, p_in.max, nuioin);
    }
    if (p_out.max >= nuioou) {
        fatal(MSG_ERR_OUT_PORT, p_out.mn, p_out.max, nuioou);
    }

    // a #LKSYNC on a link the program does not use is a typo
    for (int k = 0; k < MAX_LINKS; k++) {
        if (l_sync[k] && !l_tom[k] && !l_cad[k]) {
            fatal(MSG_ERR_LINK_SYNC, k, k);
        }
    }

    // close the .mif files ---------------------------------------------------

    // The .mif files hold the program's words only, not up to the power of two
    // the address reaches. Padding them took away Quartus's "Critical Warning
    // (127005): Memory depth (4) in the design file differs from memory depth
    // (3)", given for the small memories it builds in logic, but cost a block
    // RAM on bigger ones (test46 on a Zynq-7010: 4 -> 5 RAMB36, 2026-10-21), so
    // the warning stays: the rest of the memory is set to 0, never addressed.
    for (int i = n_dat_used; i < n_dat; i++) {
        fprintf(f_data, "%s\n", itob(0, nubits)); // padding (see eval_init)
    }

    {
        char *path = xasprintf("%s/%s_inst.mif", proc_dir, prname);
        out_close(f_instr, path);
        free(path);
        path = xasprintf("%s/%s_data.mif", proc_dir, prname);
        out_close(f_data, path);
        free(path);
    }

    // what the two memories do not say, for leancomp (#266): where each array
    // is, which instructions reach the memory through a pointer, which array
    // an instruction with a constant offset names, and the words whose
    // address the program takes
    {
        char *path = xasprintf("%s/data_map.txt", temp_dir);
        FILE *f_map = out_open(path);
        var_map(f_map);
        for (int i = 0; i < n_ptr; i++) {
            fprintf(f_map, "pointer %d\n", ptr_ins[i]);
        }
        for (int i = 0; i < n_oft; i++) {
            fprintf(f_map, "base %d %d\n", oft_ins[i], oft_base[i]);
        }
        for (int i = 0; i < n_lea; i++) {
            fprintf(f_map, "taken %d\n", lea_addr[i]);
        }
        out_close(f_map, path);
        free(path);
    }

    // check floating-point consistency ---------------------------------------

    // the float format matters only to a program with float: a float opcode
    // here (the final assembly), a float word in data memory (f2mf checked it)
    if (opc_float()) {
        eval_fp_check();
    }
    if (fround < 0 || fround > 2) {
        fatal(MSG_ERR_FROUND_RANGE);
    }
    if (pipe_opts < 0 || pipe_opts > 7) {
        fatal(MSG_ERR_PIPELN_RANGE, pipe_opts);
    }
    if (!ck_step_ok(ck_step)) {
        fatal(MSG_ERR_CKSTEP_RANGE, ck_step);
    }

    // the narrowest mantissas the float multiplier and divider are built for
    // (#191): ula_fmlt at #FROUND 2 selects mult[NBMANT-4:0] for its sticky
    // bit, ula_fdiv and ula_div_sh m1[NBMANT-1:1]; narrower, their Verilog
    // does not elaborate. Only a program that has the unit is held to it.
    if (opc_unit("MLT", 1) && fround == 2 && nbmant < 4) {
        fatal(MSG_ERR_FP_MANT_FMLT, nbmant);
    }
    if (opc_unit("DIV", 1) && nbmant < 2) {
        fatal(MSG_ERR_FP_MANT_FDIV, nbmant);
    }

    // norm() divides by NUGAIN in hardware (ula_nrm: in / NUGAIN). A power of
    // two is a shift; anything else infers a constant divider that becomes
    // the ALU's critical path (Yosys, 32 bits: 100 -> 70 LUT levels, 3 -> 38,
    // against 12 for 64). This is the one gate every front end passes through.
    if (nugain <= 0 || (nugain & (nugain - 1)) != 0) {
        fatal(MSG_ERR_NUGAIN_POW2, nugain);
    }
    // and it is a signed NUBITS-bit parameter: 128 at 8 bits is -128, and
    // norm() divided by a negative number. Only a program that uses norm()
    // is held to it; the others get NUGAIN 1 (hdl.c), a value nothing reads
    if (opc_norm() && nubits < 63 && (long long)nugain > (1LL << (nubits - 1)) - 1) {
        fatal(MSG_ERR_NUGAIN_RANGE, nugain, nubits, (int)((1LL << (nubits - 1)) - 1));
    }

    // v[k) reverses the index's low FFTSIZ bits; the data memory must have at
    // least that many address bits, or the hardware's address is a reversed
    // part-select (#168). A memory of exactly 2^FFTSIZ words is fine (core.sv)
    if (opc_fft()) {
        int mdataw = 0;
        while ((1 << mdataw) < n_dat) {
            mdataw++;
        }
        if (fftsiz > mdataw) {
            fatal(MSG_ERR_FFTSIZ_MEM, fftsiz, fftsiz, n_dat, mdataw, fftsiz, fftsiz);
        }
    }

    // finalize simulation ----------------------------------------------------

    sim_finish();

    // generate hdl files -----------------------------------------------------

    hdl_vv_file(n_ins, n_dat, nbopr, itr_addr,
                toaqui_addr);           // top-level verilog file for the processor
    hdl_tb_file(itr_addr, toaqui_addr); // verilog testbench file
}
