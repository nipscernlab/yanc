// ----------------------------------------------------------------------------
// global routines and variables used to generate the .mif memory files -------
// as the lexer scans the .asm ------------------------------------------------
// ----------------------------------------------------------------------------

// global variables -----------------------------------------------------------

// directories used to access the .mif and .v files
extern char *proc_dir;          // processor directory
extern char *temp_dir;          // Tmp folder directory
extern char * hdl_dir;          // HDL folder directory
extern char * mac_dir;          // Macros folder directory

// stores the directive values
extern char *prname;            // processor name
extern int  nubits;            // ALU word width (bits)
extern int  nbmant;            // mantissa width (bits)
extern int  nbexpo;            // exponent width (bits)
extern int  ddepth;            // data stack depth
extern int  sdepth;            // subroutine stack depth
extern int  ddepth_set;        // #NDSTAC was in the .asm
extern int  sdepth_set;        // #SDEPTH was in the .asm
extern int  itr_addr;          // the #ITRAD address (0: none)
extern int  nuioin;            // number of input ports
extern int  nuioou;            // number of output ports
extern int  nugain;            // division constant
extern int  fftsiz;            // FFT size (bits)
extern int  fround;            // float rounding level (0 legacy, 1 truncation + saturation, 2 nearest even)
extern int  pipe_opts;         // pipeline options (#PIPELN, #237, #240)
extern int  ck_step;           // clocks a step (#CKSTEP, #270)

// global functions -----------------------------------------------------------

int get_n_ins();               // number of instructions (only use after eval_init())
int inn_used(int i);           // tells whether input port i was used
int out_used(int i);           // tells whether output port i was used
const char *src_dir(void);     // the folder of the source: the user's own files (array inits, input_N.txt, cade_k.txt)
const char *src_rel(void);     // the same, relative to the output folder (as the testbench names it)

// links to partner processors (docs/design/toma-and-cade-links.md), from TOM k / CAD k
// and #LKSYNC k
int lnk_count();               // link slots: highest link number used + 1 (0: no link)
int lnk_tom  (int k);          // the program has TOM k
int lnk_cad  (int k);          // the program has CAD k
int lnk_sync (int k);          // #LKSYNC k: no synchronizer on link k

// functions used in the lexer (.l) -------------------------------------------

void eval_init  (int   clk  , int clk_n);
void eval_direct(int   next_state);
void eval_opcode(int   op   , int next_state, char *text, char *nome);
void eval_opernd(char *va   , int is_const);
void eval_finish();
// the processor generated, in one block (#57): the word, the float, the
// multiplier and divider, each stack's depth and where it came from (how:
// ASM_DEPTH_SET by a directive, ASM_DEPTH_WORKED out from the program,
// ASM_DEPTH_DEFAULT when that could not be done), and the memories
enum { ASM_DEPTH_SET, ASM_DEPTH_WORKED, ASM_DEPTH_DEFAULT };
void eval_summary(int d_how, int s_how);
void eval_fp_check();         // stops on a float format that cannot work (only when the program uses float)
