%{

#include "../Headers/eval.h"
#include "../Headers/hdl.h"
#include "../Headers/messages.h"
#include "../Headers/args.h"
#include "../Headers/pass1.h"
#include "../../common/console_utf8.h"
#include "../../common/asm_share.h"
#include "../../common/sarif.h"

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

%}

%option nounput noinput

INNUM  [-+]?[0-9]+
FLNUM  [-+]?(0|[1-9]+[0-9]*)\.?[0-9]*([eE][-+]?[0-9]+)?

VARIA   [a-zA-Z_][a-zA-Z0-9_]*
LABEL  @[a-zA-Z_][a-zA-Z0-9_]*
STRIN  \"(\\.|[^\\"])*\"

COMEN  "//"[^\n]*
EMPTY  [ \t]
LINHA  \n
CARES  [-+*()=#;:,\]\[{}<>~!%/&^|]

%%

"#PRNAME"  ;                                        // must be recognized to avoid an error
"#NUBITS"  ;                                        // same goes for everyone below
"#NBMANT"  ;
"#NBEXPO"  ;
"#NDSTAC"  eval_direct( 5);                         // data stack depth
"#SDEPTH"  eval_direct( 6);                         // subroutine stack depth
"#NUIOIN"  eval_direct( 7);                         // number of input ports
"#NUIOOU"  eval_direct( 8);                         // number of output ports
"#LKSYNC"  eval_direct(30);                         // #LKSYNC k: the partner on link k runs on my clock (no synchronizer)
"#NUGAIN"  eval_direct( 9);                         // division constant for the norm() function
"#FFTSIZ"  eval_direct(10);                         // FFT size (bits)
"#FROUND"  eval_direct(25);                         // float rounding level (0, 1 or 2)
"#PIPELN"  eval_direct(42);                         // pipeline options, added up (#237, #240)
"#CKSTEP"  eval_direct(43);                         // clocks a step (#270)

"#array"   eval_direct(11);                         // regular array
"#arrays"  eval_direct(14);                         // array with initialization file
"#arrayd"  eval_direct(31);                         // array with its initial values on the line
"#arrayo"  eval_direct(37);                         // #arrayo <name> <type> <size> <base> <offset>: an array in the words of base

"#ITRAD"                  ;                         // interrupt address point
"#TOAQUI"                 ;                         // #TOAQUI marker (consumed by the first pass; ignored here)
"#SHARE"   eval_direct(26);                         // #SHARE <name> <home>: <name> uses the data word of <home>

   "LOD"   eval_opcode(  1,18, yytext,    "LOD"  ); // loads data from memory
 "P_LOD"   eval_opcode(  2,18, yytext,  "P_LOD"  ); // PUSH + LOD
   "LDI"   eval_opcode(  3,28, yytext,    "LDI"  ); // LOD with indirect addressing (index in acc); a number as operand is the raw base (LDI 0 = mem[acc])
   "ILI"   eval_opcode(  4,28, yytext,    "ILI"  ); // LOD with reverse indirect addressing (FFT)

   "SET"   eval_opcode(  5,18, yytext,    "SET"  ); // stores data in memory
   "SET_P" eval_opcode(  6,18, yytext,    "SET_P"); // SET + POP
   "STI"   eval_opcode(  7,28, yytext,    "STI"  ); // SET with indirect addressing (index on stack); a number as operand is the raw base (STI 0 = mem[stack])
   "ISI"   eval_opcode(  8,28, yytext,    "ISI"  ); // SET with reverse indirect addressing (FFT)

   "PSH"   eval_opcode(  9, 0, yytext,    "PSH"  ); // pushes data onto the stack
   "POP"   eval_opcode( 10, 0, yytext,    "POP"  ); // pops data from the stack

   "INN"   eval_opcode( 11,20, yytext,    "INN"  ); // data input
 "F_INN"   eval_opcode( 12,20, yytext,  "F_INN"  ); // floating-point data input
 "P_INN"   eval_opcode( 13,20, yytext,  "P_INN"  ); // PUSH +   INN
"PF_INN"   eval_opcode( 14,20, yytext, "PF_INN"  ); // PUSH + F_INN
   "OUT"   eval_opcode( 15,21, yytext,    "OUT"  ); // data output

   "JMP"   eval_opcode( 16,19, yytext,    ""     ); // unconditional jump
   "JIZ"   eval_opcode( 17,19, yytext,    "JIZ"  ); // jump if acc is zero
   "JNZ"   eval_opcode( 18,19, yytext,    "JNZ"  ); // jump if acc is not zero

   "CAL"   eval_opcode( 19,19, yytext,    "CAL"  ); // subroutine call
   "RET"   eval_opcode( 20, 0, yytext,    ""     ); // subroutine return
   "TOM"   eval_opcode( 21,29, yytext,    "TOM"  ); // toma: offer acc on link <operand>, wait (jump to itself) until taken
   "CAD"   eval_opcode( 22,29, yytext,    "CAD"  ); // cade: wait (jump to itself) until link <operand> offers, then take it into acc

   "ADD"   eval_opcode( 23,18, yytext,    "ADD"  ); // fixed-point addition with memory
 "S_ADD"   eval_opcode( 24, 0, yytext,  "S_ADD"  ); // fixed-point addition with stack
 "F_ADD"   eval_opcode( 33,18, yytext,  "F_ADD"  ); // floating-point addition with memory
"SF_ADD"   eval_opcode( 34, 0, yytext, "SF_ADD"  ); // floating-point addition with stack

   "MLT"   eval_opcode( 25,18, yytext,    "MLT"  ); // fixed-point multiplication with memory
 "S_MLT"   eval_opcode( 26, 0, yytext,  "S_MLT"  ); // fixed-point multiplication with stack
 "F_MLT"   eval_opcode( 39,18, yytext,  "F_MLT"  ); // floating-point multiplication with memory
"SF_MLT"   eval_opcode( 40, 0, yytext, "SF_MLT"  ); // floating-point multiplication with stack

   "DIV"   eval_opcode( 27,18, yytext,    "DIV"  ); // starts a fixed-point division with memory
 "S_DIV"   eval_opcode( 28, 0, yytext,  "S_DIV"  ); // starts a fixed-point division with stack
 "F_DIV"   eval_opcode( 41,18, yytext,  "F_DIV"  ); // starts a floating-point division with memory
"SF_DIV"   eval_opcode( 42, 0, yytext, "SF_DIV"  ); // starts a floating-point division with stack

   "MOD"   eval_opcode( 29,18, yytext,    "MOD"  ); // starts a fixed-point division with memory, for REM
 "S_MOD"   eval_opcode( 30, 0, yytext,  "S_MOD"  ); // starts a fixed-point division with stack, for REM

   "SGN"   eval_opcode( 31,18, yytext,    "SGN"  ); // fixed-point sign with memory
 "S_SGN"   eval_opcode( 32, 0, yytext,  "S_SGN"  ); // fixed-point sign with stack
 "F_SGN"   eval_opcode( 43,18, yytext,  "F_SGN"  ); // floating-point sign with memory
"SF_SGN"   eval_opcode( 44, 0, yytext, "SF_SGN"  ); // floating-point sign with stack

   "NEG"   eval_opcode( 47, 0, yytext,    "NEG"  ); // fixed-point negation with acc
   "NEG_M" eval_opcode( 48,18, yytext,    "NEG_M"); // fixed-point negation with memory
 "P_NEG_M" eval_opcode( 49,18, yytext,  "P_NEG_M"); // PUSH +   NEG_M
 "F_NEG"   eval_opcode( 65, 0, yytext,  "F_NEG"  ); // floating-point negation with acc
 "F_NEG_M" eval_opcode( 66,18, yytext,  "F_NEG_M"); // floating-point negation with memory
"PF_NEG_M" eval_opcode( 67,18, yytext, "PF_NEG_M"); // PUSH + F_NEG_M

   "ABS"   eval_opcode( 50, 0, yytext,    "ABS"  ); // fixed-point abs with acc
   "ABS_M" eval_opcode( 51,18, yytext,    "ABS_M"); // fixed-point abs with memory
 "P_ABS_M" eval_opcode( 52,18, yytext,  "P_ABS_M"); // PUSH +   ABS_M
 "F_ABS"   eval_opcode( 68, 0, yytext,  "F_ABS"  ); // floating-point abs with acc
 "F_ABS_M" eval_opcode( 69,18, yytext,  "F_ABS_M"); // floating-point abs with memory
"PF_ABS_M" eval_opcode( 70,18, yytext, "PF_ABS_M"); // PUSH + F_ABS_M

   "PST"   eval_opcode( 53, 0, yytext,    "PST"  ); // clears if negative, fixed-point with acc
   "PST_M" eval_opcode( 54,18, yytext,    "PST_M"); // clears if negative, fixed-point with memory
 "P_PST_M" eval_opcode( 55,18, yytext,  "P_PST_M"); // PUSH +   PST_M
 "F_PST"   eval_opcode( 71, 0, yytext,  "F_PST"  ); // clears if negative, floating-point with acc
 "F_PST_M" eval_opcode( 72,18, yytext,  "F_PST_M"); // clears if negative, floating-point with memory
"PF_PST_M" eval_opcode( 73,18, yytext, "PF_PST_M"); // PUSH + F_PST_M

   "NRM"   eval_opcode( 56, 0, yytext,    "NRM"  ); // divides by constant, fixed-point with acc
   "NRM_M" eval_opcode( 57,18, yytext,    "NRM_M"); // divides by constant, fixed-point with memory
 "P_NRM_M" eval_opcode( 58,18, yytext,  "P_NRM_M"); // PUSH +   NRM_M

   "I2F"   eval_opcode( 77, 0, yytext,    "I2F"  ); // int2float with acc
   "I2F_M" eval_opcode( 78,18, yytext,    "I2F_M"); // int2float with mem
 "P_I2F_M" eval_opcode( 79,18, yytext,  "P_I2F_M"); // PUSH + I2F_M

   "F2I"   eval_opcode( 80, 0, yytext,    "F2I"  ); // float2int with acc
   "F2I_M" eval_opcode( 81,18, yytext,    "F2I_M"); // float2int with mem
 "P_F2I_M" eval_opcode( 82,18, yytext,  "P_F2I_M"); // PUSH + F2I_M

   "AND"   eval_opcode( 83,18, yytext,    "AND"  ); // and with memory
 "S_AND"   eval_opcode( 84, 0, yytext,  "S_AND"  ); // and with stack
   "ORR"   eval_opcode( 85,18, yytext,    "ORR"  ); // or  with memory
 "S_ORR"   eval_opcode( 86, 0, yytext,  "S_ORR"  ); // or  with stack
   "XOR"   eval_opcode( 87,18, yytext,    "XOR"  ); // xor with memory
 "S_XOR"   eval_opcode( 88, 0, yytext,  "S_XOR"  ); // xor with stack

   "INV"   eval_opcode( 59, 0, yytext,    "INV"  ); // not with acc
   "INV_M" eval_opcode( 60,18, yytext,    "INV_M"); // not with mem
 "P_INV_M" eval_opcode( 61,18, yytext,  "P_INV_M"); // PUSH + INV_M

   "LAN"   eval_opcode( 89,18, yytext,    "LAN"  ); // logical and with memory
 "S_LAN"   eval_opcode( 90, 0, yytext,  "S_LAN"  ); // logical and with stack
   "LOR"   eval_opcode( 91,18, yytext,    "LOR"  ); // logical or  with memory
 "S_LOR"   eval_opcode( 92, 0, yytext,  "S_LOR"  ); // logical or  with stack

   "LIN"   eval_opcode( 62, 0, yytext,    "LIN"  ); // logical inversion with acc
   "LIN_M" eval_opcode( 63,18, yytext,    "LIN_M"); // logical inversion with mem
 "P_LIN_M" eval_opcode( 64,18, yytext,  "P_LIN_M"); // PUSH + LIN_M

   "LES"   eval_opcode( 93,18, yytext,    "LES"  ); // less than, fixed-point with memory
 "S_LES"   eval_opcode( 94, 0, yytext,  "S_LES"  ); // less than, fixed-point with stack
 "F_LES"   eval_opcode( 99,18, yytext,  "F_LES"  ); // less than, floating-point with memory
"SF_LES"   eval_opcode(100, 0, yytext, "SF_LES"  ); // less than, floating-point with stack

   "GRE"   eval_opcode( 95,18, yytext,    "GRE"  ); // greater than, fixed-point with memory
 "S_GRE"   eval_opcode( 96, 0, yytext,  "S_GRE"  ); // greater than, fixed-point with stack
 "F_GRE"   eval_opcode(101,18, yytext,  "F_GRE"  ); // greater than, floating-point with memory
"SF_GRE"   eval_opcode(102, 0, yytext, "SF_GRE"  ); // greater than, floating-point with stack

   "EQU"   eval_opcode( 97,18, yytext,    "EQU"  ); // equal to, with memory
 "S_EQU"   eval_opcode( 98, 0, yytext,  "S_EQU"  ); // equal to, with stack

   "SHL"   eval_opcode(103,18, yytext,    "SHL"  ); // shift left  with memory
 "S_SHL"   eval_opcode(104, 0, yytext,  "S_SHL"  ); // shift left  with stack
   "SHR"   eval_opcode(105,18, yytext,    "SHR"  ); // shift right with memory
 "S_SHR"   eval_opcode(106, 0, yytext,  "S_SHR"  ); // shift right with stack
   "SRS"   eval_opcode(107,18, yytext,    "SRS"  ); // arithmetic shift right with memory
 "S_SRS"   eval_opcode(108, 0, yytext,  "S_SRS"  ); // arithmetic shift right with stack
   "INC"   eval_opcode(109,18, yytext,    "INC"  ); // increments a data word in place, the acc gets it (#203)
 "P_INC"   eval_opcode(110,18, yytext,  "P_INC"  ); // PUSH + INC

   /* the read of a division's result, the last word of `<div> x; NOP...; <read>` */
   /* (docs/design/pipeln-and-division.md, section 4; its own opcode since #113)   */
   "QUO"   eval_opcode(111, 0, yytext,    "QUO"  ); // acc = the quotient of the DIV / S_DIV four words before (#113)
   "REM"   eval_opcode(112, 0, yytext,    "REM"  ); // acc = the remainder of the MOD / S_MOD four words before (#113)
 "F_QUO"   eval_opcode(113, 0, yytext,  "F_QUO"  ); // acc = the quotient of the F_DIV / SF_DIV three words before (four with DIV/MOD in the program)

   /* the high word of a product (#241) */
   "MLH"   eval_opcode(114,18, yytext,    "MLH"  ); // acc = the high word of the signed product of acc and memory
 "S_MLH"   eval_opcode(115, 0, yytext,  "S_MLH"  ); // MLH with stack

   /* the bursts out (#242) and in (#260) */
   "BOT"   eval_opcode(116,21, yytext,    "BOT"  ); // mem[acc .. acc + N - 1] to the port, N popped
   "BIN"   eval_opcode(117,20, yytext,    "BIN"  ); // the words of the port to mem[acc .. acc + N - 1], N popped (#260)

   /* the link bursts (#262) */
   "TMB"   eval_opcode(118,29, yytext,    "TMB"  ); // mem[acc .. acc + N - 1] to the partner on link <operand>, N popped
   "CDB"   eval_opcode(119,29, yytext,    "CDB"  ); // the words of the partner on link <operand> to mem[acc ..], N popped

   /* special instructions */

   "NOP"   eval_opcode(  0, 0, yytext,    ""     ); // no operation
 "F_ROT"   eval_opcode( 74, 0, yytext,  "F_ROT"  ); // nearest power-of-two square-root approximation (with ACC)
 "F_SU1"   eval_opcode( 35,18, yytext,  "F_SU1"  ); // floating-point subtraction with memory at input 1
 "F_SU2"   eval_opcode( 36,18, yytext,  "F_SU2"  ); // floating-point subtraction with memory at input 2
"SF_SU1"   eval_opcode( 37, 0, yytext, "SF_SU1"  ); // floating-point subtraction with stack at input 1
"SF_SU2"   eval_opcode( 38, 0, yytext, "SF_SU2"  ); // floating-point subtraction with stack at input 2

   /* scale-by-2^k and exponent-extract */

 "F_SCL"   eval_opcode( 45,18, yytext,  "F_SCL"  ); // scale float by 2^k, k from memory
"SF_SCL"   eval_opcode( 46, 0, yytext, "SF_SCL"  ); // scale float by 2^k, k from stack
   "XPO"   eval_opcode( 75, 0, yytext,    "XPO"  ); // base-2 exponent of float (acc) as int
 "XPO_M"   eval_opcode( 76,18, yytext,  "XPO_M"  ); // base-2 exponent of float (memory) as int

   /* pseudo instructions */
   /* avoid indirect addressing */

   "LEA"   eval_opcode(  1,24, yytext,    "LOD"  ); // load-effective-address: acc = &var (pseudo, expands to LOD <const>)
 "P_LEA"   eval_opcode(  2,24, yytext,  "P_LOD"  ); // PUSH + LEA (pseudo, expands to P_LOD <const>, #242)



   "LOD_V" eval_opcode(  1,22, yytext,    "LOD"  ); //   LOD with constant offset
 "P_LOD_V" eval_opcode(  2,22, yytext,  "P_LOD"  ); // P_LOD with constant offset
   "SET_V" eval_opcode(  5,22, yytext,    "SET"  ); //   SET with constant offset
   "ADD_V" eval_opcode( 23,22, yytext,    "ADD"  ); //   ADD with constant offset
 "F_ADD_V" eval_opcode( 33,22, yytext,  "F_ADD"  ); // F_ADD with constant offset
   "MLT_V" eval_opcode( 25,22, yytext,    "MLT"  ); //   MLT with constant offset
 "F_MLT_V" eval_opcode( 39,22, yytext,  "F_MLT"  ); // F_MLT with constant offset
   "LDI_V" eval_opcode(  3,22, yytext,    "LDI"  ); //   LDI with constant offset: mem[base + offset + acc]
   "STI_V" eval_opcode(  7,22, yytext,    "STI"  ); //   STI with constant offset: mem[base + offset + stack top]

{VARIA}    eval_opernd(yytext,0); // used on ALU instructions with variables (IDs)
{INNUM}    eval_opernd(yytext,1); // used on ALU instructions with an int constant
{FLNUM}    eval_opernd(yytext,2); // used on ALU instructions with a float constant

{STRIN}    eval_opernd(yytext,0); // used on instructions with strings (e.g. array initialization file)
{LABEL}

{COMEN}
{EMPTY}
{LINHA}
{CARES}

.;
%%

// the compilers' instruction count (prog_log.txt "num_ins", which sizes the
// source-line table of the waveform) grows by `more` words; nothing to do
// for an .asm written by hand, which has no prog_log.txt
static void add_num_ins(const char *dir, int more)
{
  char path[2048]; snprintf(path, sizeof(path), "%s/prog_log.txt", dir);
  FILE *f = fopen(path, "r");
  if (!f) return;
  char *text = NULL; size_t len = 0, cap = 0; char line[1024];
  while (fgets(line, sizeof(line), f))
  {
    int v;
    if (sscanf(line, "num_ins %d", &v) == 1) snprintf(line, sizeof(line), "num_ins %d\n", v + more);
    size_t k = strlen(line);
    if (len + k + 1 > cap) { cap = 2 * (len + k + 1); text = realloc(text, cap); }
    memcpy(text + len, line, k + 1); len += k;
  }
  fclose(f);
  if ((f = fopen(path, "w"))) { if (text) fputs(text, f); fclose(f); }
  free(text);
}

// the copy of the .asm the passes read (#175), removed on every way out; an
// error stops a pass with the copy still open, and Windows removes no open
// file, so the two scanners' files are closed first
extern FILE *appin;                          // the first pass's scanner (pass1.l)
static char work_path[2048];
static void remove_work(void)
{
  if (appin && appin != stdin) { fclose(appin); appin = NULL; }
  if (yyin  && yyin  != stdin) { fclose(yyin);  yyin  = NULL; }
  if (work_path[0]) remove(work_path);
}

static int copy_file(const char *from, const char *to)
{
  FILE *in = fopen(from, "rb");
  if (!in) return 0;
  FILE *out = fopen(to, "wb");
  if (!out) { fclose(in); return 0; }
  char buf[8192]; size_t k; int ok = 1;
  while ((k = fread(buf, 1, sizeof(buf), in)) > 0) if (fwrite(buf, 1, k, out) != k) ok = 0;
  fclose(in);
  if (fclose(out) != 0) ok = 0;
  return ok;
}

int main(int argc, char *argv[])
{
  console_utf8();                            // the PT messages are UTF-8 (Windows console)
  parse_lang_flag(&argc, argv);              // --lang=en|pt (removes it from argv)

  cli_args a;
  cli_parse(argc, argv, &a);                 // parses the named options (or exits with usage)

  msg_source(a.input);

  proc_dir = a.proc_dir;                     // output folder: the folder of the .asm (everything asmcomp writes goes here)
   hdl_dir = a.hdl_dir;                      // HDL folder path
   mac_dir = a.macros_dir;                   // Macros folder path
  temp_dir = a.temp_dir;                     // the same folder: the tables of the compilers are read from here

  // code no path reaches is not in the processor (#175), and with #PIPELN
  // options 2 and 4 the slot after an MLT or a normalised operation takes the
  // instruction before it (#237, #240): the compilers do both themselves
  // (asm_passes), a hand-written .asm, which has no prog_log.txt beside it, has
  // them done here. The passes work on a copy, so the user's file keeps its
  // routines and a second run finds the file it found the first time, and a
  // dropped line becomes an empty one, so a message about a line still points
  // at the user's line
  char pc_path[2048]; snprintf(pc_path, sizeof(pc_path), "%s/pc_%s_mem.txt", a.temp_dir, a.name);
  const char *src = a.input;                 // what the passes below read
  char log_path[2048]; snprintf(log_path, sizeof(log_path), "%s/prog_log.txt", a.temp_dir);
  FILE *lf = fopen(log_path, "r");
  if (lf) fclose(lf);
  else
  {
    snprintf(work_path, sizeof(work_path), "%s/%s_reach.asm", a.temp_dir, a.name);
    if (!copy_file(a.input, work_path)) fatal(MSG_ERR_CANT_OPEN_FILE, work_path);
    atexit(remove_work);
    if (asm_reach(work_path, NULL, 1) < 0) fatal(MSG_ERR_CANT_OPEN_FILE, work_path);
    if (asm_mltslot(work_path, NULL) < 0) fatal(MSG_ERR_CANT_OPEN_FILE, work_path);
    src = work_path;
  }

  // a JIZ/JNZ/LDI/ILI right after a float operation gets a NOP (they read the ALU
  // before the normaliser; Compilers/common/asm_share.h); the source-line map
  // and the instruction count of the compilers follow. A NOP it put there
  // makes the operand ready, so a second run adds none
  int jn = asm_normnop(src, pc_path);
  if (jn < 0) fatal(MSG_ERR_CANT_OPEN_FILE, src);
  if (jn > 0) add_num_ins(a.temp_dir, jn);

  pass1_run(src, a.temp_dir, a.name);        // first pass: app_log.txt (name, labels, sizes)

  yyin = fopen(src, "r");                    // second pass: the .asm again
  if (yyin == NULL) fatal(MSG_ERR_CANT_OPEN_FILE, src);
  eval_init(a.freq, a.clocks);               // initialize the state variables
  yylex();                                   // run the lexer
  fclose(yyin);                              // close the .asm file
  yyin = NULL;

  // a stack the .asm leaves undeclared is as deep as the program goes
  // (asm_depth, Compilers/common/asm_share.h); when that cannot be worked out
  // (recursion, ...) it keeps the default, and the stacks may then be most
  // of the processor (#54): a warning, not an Info line
  // A program with #ITRAD walks it even with both depths set: a #PRACA pulse
  // empties both stacks (core.sv), so they must be empty right before the
  // #ITRAD point on every path of the program that reaches it, or the pulse
  // would drop words the code after it still needs (#188).
  int d_how = ddepth_set ? ASM_DEPTH_SET : ASM_DEPTH_DEFAULT;
  int s_how = sdepth_set ? ASM_DEPTH_SET : ASM_DEPTH_DEFAULT;
  if (!sdepth_set || !ddepth_set || itr_addr != 0)
  {
    int s, d, held = 0;
    const char *why = NULL;
    if (asm_depth(src, &s, &d, &held, &why) > 0)
    {
      if (held < 0) fatal(MSG_ERR_ITRAD_CALL);
      if (held > 0) fatal(MSG_ERR_ITRAD_DATA, held);
      if (!sdepth_set) { sdepth = s; s_how = ASM_DEPTH_WORKED; }
      if (!ddepth_set) { ddepth = d; d_how = ASM_DEPTH_WORKED; }
      if (!sdepth_set || !ddepth_set) printf(MSG_INFO_STACK_DEPTHS, sdepth, ddepth);
    }
    else if (why && (!sdepth_set || !ddepth_set)) warn(MSG_WARN_STACK_DEFAULT, why, sdepth_set ? ddepth : sdepth);
    else if (why) warn(MSG_WARN_ITRAD_UNCHECKED, why);
  }

  eval_finish();                             // finalize the assembler
  eval_summary(d_how, s_how);                // what came out, in one place (#57)

  printf(MSG_OK_ASM_DONE);
  sarif_done();

  return 0;
}

int yywrap(void) {return 1;}
