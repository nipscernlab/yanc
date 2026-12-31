/*
    Features unique to C+-

    - Directive  #PRACA         : marks the return point for a reset on the itr pin
    - Directive  #TOAQUI        : marks an address that the cheguei pin reflects (PC == addr)
    - Directive  #WAVE a, b     : keeps variables never read, to see them in the waveform

    - comp data type (for complex numbers): e.g. comp a = 3+4i;

    - StdLib      in(.)  : reads external data
    - StdLib     fin(.)  : reads external data (converting to float)
    - StdLib     out(.,.): writes outside the processor
    - StdLib    fout(.,.): writes outside the processor (converting to float)
    - StdLib    norm(.)  : function that divides the argument by the constant given by #NUGAIN (avoids using the ALU divider)
    - StdLib  sign(.,.)  : returns the second argument with the sign of the first (saves a lot of code, try it out yourself)
    - StdLib    pset(.)  : function that returns zero if the argument is negative (avoids if(x<0) x = 0;)
    - StdLib     abs(.)  : function that returns the absolute value (avoids if(x<0) x = -x;). For complex numbers, returns the magnitude
    - StdLib    copy(.,.): copies the value of the first argument into the second (no type checking)
    - StdLib    sqrt(.)  : returns the square root (float; principal root for a complex argument)
    - StdLib    atan(.)  : returns the arctangent. Produces a float
    - StdLib     sin(.)  : returns the sine    of a number
    - StdLib     cos(.)  : returns the cosine  of a number
    - StdLib     tan(.)  : returns the tangent of a number (dedicated minimax, not sin/cos)
    - StdLib    cosh(.)  : hyperbolic cosine (e^x+e^-x)/2
    - StdLib    sinh(.)  : hyperbolic sine   (e^x-e^-x)/2
    - StdLib    tanh(.)  : hyperbolic tangent (e^2x-1)/(e^2x+1)
    - StdLib     exp(.)  : returns e^x (exponential). Produces a float
    - StdLib     log(.)  : returns the natural logarithm (ln). Produces a float
    - StdLib     pow(.,.): returns x^y. Const int exponent -> square-and-multiply; int var -> runtime loop; else exp(y*ln x)
    - StdLib   floor(.)  : largest integral float <= x   (returns a float)
    - StdLib    ceil(.)  : smallest integral float >= x  (returns a float)
    - StdLib   round(.)  : nearest integral float, ties away from zero (returns a float)
    - StdLib    real(.)  : returns the real part of a complex number
    - StdLib    imag(.)  : returns the imag part of a complex number
    - StdLib    fase(.)  : returns the phase    of a complex number
    - StdLib    mod2(.)  : squared magnitude    of a complex number
    - StdLib complex(.,.): creates a complex number from two reals
    - StdLib    conj(.)  : complex conjugate (a-bi); a real x becomes x+0i (always returns a comp)

    - Operator >>> : right shift with twos-complement (shift preserving the sign)

    - Array initializable from a file. The array memory is filled at compile time. (e.g. int x[128] "values.txt";)
    - Array with reversed index. Used in FFT (e.g. x[j) = exp;) the bits of i are reversed.

    - Dirac notation (linear algebra), as expressions (docs/design/dirac-expressions.md):
      a chain of array names between bars, |a>, <a|, |M|, |M|a>, <a|M|b>, |A|B|x>:
      the first name is a bra when the chain opens with <, the last a ket when
      it closes with >, every other name a matrix. Juxtaposition is the product
      (c|a>, |a><b|, |A||B|), between + and * in precedence. |I|, |0> and
      |in(p)> take their size from the context. The shapes are checked
      (shapecheck_expr in ast.c).
      x = <a|b>;            -> a number
      a # expression;       -> the vector or matrix a receives the expression
      float a[N] # expr;    -> the same, in a declaration
      out(p, c|a>);         -> OUT of each element of a, times c
      a # c -> |a>;         -> shift register
      Every combination whose shapes fit is computed in loops (dirac.c);
      |I| only on its own or times a number, and no comp yet.
*/

%{

#include <stdlib.h>
#include <string.h>

#include "../Headers/interrupt.h"         // interrupt handling
#include "../Headers/oper.h"        // ALU operations
#include "../Headers/stdlib.h"      // SAPHO standard library
#include "../Headers/control_flow.h"      // jump management (if/else while)
#include "../Headers/global.h"      // global variables and functions
#include "../Headers/macros.h"      // assembler macros
#include "../Headers/functions.h"     // function creation and usage
#include "../Headers/data_use.h"    // data usage
#include "../Headers/symbols.h"   // variable table
#include "../Headers/directives.h"   // compilation directives
#include "../Headers/data_declar.h" // data declaration
#include "../Headers/data_assign.h" // data assignment
#include "../Headers/array_index.h" // array index handling
#include "../Headers/messages.h"    // PT/EN bilingual support
#include "../Headers/args.h"        // command-line argument parsing
#include "../Headers/diag.h"        // fatal(): stop on an error
#include "../../common/sarif.h"     // sarif_done(): the log of --sarif has no error
#include "../../common/console_utf8.h" // UTF-8 messages on a Windows console

// required flex/bison variables ----------------------------------------------

int   yylex  (void);
void  yyerror(char const *s);

%}

// Bison emits the YYSTYPE union into y.tab.h as well, so types referenced
// by %union must be declared before y.tab.h is included by the lexer.
%code requires {
    #include "../Headers/ast.h"
}

%union {
    int        ival;  // legacy: variable id, type code, INUM literal, etc.
    expr_node *eval;  // expression subtree carried by exp / terminal reductions
}

// tokens with no assignment --------------------------------------------------

%token PRNAME NUBITS NBMANT NBEXPO NDSTAC SDEPTH                       // directives
%token NUIOIN NUIOOU NUGAIN FFTSIZ FROUND ITRADD TOAQUI WAVE PIPELN CKSTEP    // directives
%token INN FIN OUT FOUT                                                // stdlib (I/O)
%token TOMA CADE FCADE TOMAS CADES FCADES                                    // the links to partner processors (_S: the _sync forms)
%token NRM PST ABS SGN MULH COPY                                           // stdlib (special functions)
%token SQRT ATAN SIN COS TAN EXP LOG POW                               // stdlib (non-linear functions)
%token COSH SINH TANH                                                  // stdlib (hyperbolic)
%token FLOOR CEIL ROUND                                                // stdlib (rounding)
%token REAL IMAG COMP FASE MOD2 CONJ                                   // stdlib (complex numbers)
%token WHILE DO FOR IF THEN ELSE SWITCH CASE DEFAULT RET BREAK CONTINUE   // jumps
%token SHIFTL SHIFTR SSHIFTR                                           // bit shift
%token GREQU LESEQ EQU DIF LAN LOR                                     // two-symbol logical operators
%token STATIC CONST                                                    // in front of an array's type (#234)
%token PPLUS MMINUS                                                    // ++ and --, postfix or prefix: in an expression and as a statement
%token <ival> OPASSIGN                                                 // +=, -=, ... (#208): the operation, an OP_ code
%token BRA KET EYE VZERO DBAR                                          // Dirac notation (BRA is the closing angle, KET the opening one; DBAR a bar before an array name)
%token <ival> KETIN                                                    // Dirac |in(p)>, the port as an INUM id

// terminal tokens ------------------------------------------------------------

%token <ival> TYPE ID STRING INUM FNUM CNUM NINUM NIMIN DIMIN          // comes from the lexer with an associated value

// every conflict is an error of the build: the grammar has none
%expect 0

// removes the conflict between if-with-else and if-without-else
%nonassoc THEN
%nonassoc ELSE

// important for a function parameter list
// the first parameter is the last to be parsed
%right ','

// lower in this list -> higher priority (matches C precedence)
%left LOR
%left LAN
%left '|'
%left '^'
%left '&'
%left EQU DIF
%left '>' '<' GREQU LESEQ
%left SHIFTL SHIFTR SSHIFTR
%left '+' '-'
%left JUXT DBAR KET EYE VZERO KETIN                                    // Dirac juxtaposition: (2*c)|a> and |b> + (c|a>)
%left '*' '/' '%'
%left '!' '~' PPLUS MMINUS

// par_list / par_items have no semantic value (declare_par appends ids to the
// deferred func_params[] array; func_body_begin consumes them).
//
// func_intro carries the function's v_table id up to funcao so func_ret can
// finalize the function without a mid-rule on `TYPE ID`.
%type <ival> func_intro unum asize

// expressions ride the bison stack as expr_node *. Each producer builds the
// subtree it just parsed; the statement that holds it keeps the tree, and the
// walker emits it after the parse (stmt_emit -> ast_emit_expr).
%type <eval> func_call
%type <eval> std_in std_fin std_cade std_fcade
%type <eval> std_pst std_abs std_sign std_mulh std_nrm
%type <eval> std_sqrt std_atan std_sin std_cos std_tan std_exp std_log std_pow
%type <eval> std_cosh std_sinh std_tanh
%type <eval> std_floor std_ceil std_round
%type <eval> std_real std_imag std_comp std_fase std_mod2 std_conj
%type <eval> exp terminal
%type <eval> dirac dchain

%%

// Program and its elements ---------------------------------------------------
//
// Each prog_elements reduce appends a stmt_node to the global stmt_list
// opened by parse_init. The `fim : prog` end-action fires once parsing
// completes and runs the walker over the whole program. No codegen
// reaches f_asm before this point.

fim           : prog {prog_emit();}
prog          : prog_elements | prog prog_elements
prog_elements : direct | declar | funcao

// Compilation directives -----------------------------------------------------

direct : PRNAME   ID   {fatal(MSG_ERR_PRNAME_GONE, pctx.line_num+1);} // the name is the file's
       | NUBITS unum   {directive_exec("#NUBITS",$2,DIR_NUBITS);} // ALU word width
       | NBMANT unum   {directive_exec("#NBMANT",$2,DIR_NBMANT);} // mantissa width (bits)
       | NBEXPO unum   {directive_exec("#NBEXPO",$2,DIR_NBEXPO);} // exponent width (bits)
       | NDSTAC unum   {directive_exec("#NDSTAC",$2,DIR_ASM_ONLY);} // data stack depth
       | SDEPTH unum   {directive_exec("#SDEPTH",$2,DIR_ASM_ONLY);} // subroutine stack depth
       | NUIOIN unum   {directive_exec("#NUIOIN",$2,DIR_NUIOIN);} // number of input ports
       | NUIOOU unum   {directive_exec("#NUIOOU",$2,DIR_NUIOOU);} // number of output ports
       | NUGAIN unum   {directive_exec("#NUGAIN",$2,DIR_NUGAIN);} // division constant (norm(.)): a power of two (validated)
       | FFTSIZ unum   {directive_exec("#FFTSIZ",$2,DIR_FFTSIZ);} // FFT size (2^FFTSIZ)
       | FROUND unum   {directive_exec("#FROUND",$2,DIR_FROUND);} // float rounding level: 0 legacy, 1 exact truncation + saturation, 2 nearest even
       | PIPELN unum   {directive_exec("#PIPELN",$2,DIR_PIPELN);} // pipeline options, added up: 1 short jump test and read index, 2 two-cycle MLT, 4 two-cycle normaliser (#237, #240)
       | CKSTEP unum   {directive_exec("#CKSTEP",$2,DIR_CKSTEP);} // clocks a step: 1, or 3 to 16 (#270)
       | WAVE wave_list                             // globals kept for the waveform even if never read

// Behavioral directives ------------------------------------------------------

directive_inter : ITRADD             {stmt_append(stmt_dire_inter ());} // interrupt start point (#PRACA)
           | TOAQUI             {stmt_append(stmt_dire_toaqui());} // PC tracker marker     (#TOAQUI -> cheguei pin)
           | WAVE wave_list                                      // locals kept for the waveform even if never read

wave_list : ID                 {directive_wave($1);}                   // #WAVE a, b, ...
          | wave_list ',' ID   {directive_wave($3);}

// Variable declaration -------------------------------------------------------
declar : decl_body
         // static or const in front (#234): the lexer set pctx.qual_tmp, which
         // the declarations in decl_body read; it goes back to SQ_NONE here
       | STATIC decl_body                            {pctx.qual_tmp = SQ_NONE;}
       | CONST  decl_body                            {pctx.qual_tmp = SQ_NONE;}
         // list declaration (one or more variables, each may have an initializer)
decl_body : TYPE id_list                            ';'
         // array declaration with file initialization
       | TYPE ID '[' asize ']'               STRING   ';' {declare_arr_1d($2,$4,$6    );}
       | TYPE ID '[' asize ']' '[' asize ']' STRING   ';' {declare_arr_2d($2,$4,$7,$9 );}
         // array declaration initialized between braces, as in C (the values go to the .mif)
       | TYPE ID '[' asize ']'               '=' '{' ini_list '}' ';' {declare_arr_1d_ini($2,$4   );}
       | TYPE ID '[' asize ']' '[' asize ']' '=' '{' ini_list '}' ';' {declare_arr_2d_ini($2,$4,$7);}
         // array declaration with a Dirac expression
       | TYPE ID '[' asize ']' '#' exp ';' {declare_dirac($2,$4,$7);}

id_list : IID | id_list ',' IID

// a number that is no value of the word (a size, a port, a link, a directive):
// any literal, 128 at 8 bits too
unum  : INUM  {$$ = $1;}
      | DIMIN {$$ = $1;}
asize : unum  {$$ = arr_size($1);}           // an array size, with a warning past what an index reaches

// the values between braces: constants, a row of a 2D array between inner braces
ini_list : ini_item | ini_list ',' ini_item
ini_item : ini_num
         | '{' {ini_row_open();} ini_nums '}' {ini_row_close();}
ini_nums : ini_num | ini_nums ',' ini_num
ini_num  :     INUM {ini_add(inum_word($1),1,0);}
         |    NINUM {ini_add($1,1,1);}                     // 0xFFFFFFFF: -1, a bit pattern
         |    NIMIN {ini_add(inum_min_id(),1,1);}          // 0x80000000: the most negative int
         | '-' NINUM {ini_add($2,1,0);}
         | '-' DIMIN {ini_add(inum_min_id(),1,1);}          // -128 at 8 bits: the most negative int
         |     FNUM {ini_add($1,2,0);}
         |     CNUM {ini_add($1,3,0);}                        // 2i
         | '-' CNUM {ini_add(cnum_join("0", 1, $2),3,0);}
         |     INUM '+' CNUM {ini_add(cnum_join(v_table[$1].name, 0, $3),3,0);}   // 1 + 2i
         |     INUM '-' CNUM {ini_add(cnum_join(v_table[$1].name, 1, $3),3,0);}
         |     FNUM '+' CNUM {ini_add(cnum_join(v_table[$1].name, 0, $3),3,0);}
         |     FNUM '-' CNUM {ini_add(cnum_join(v_table[$1].name, 1, $3),3,0);}
         | '-' INUM '+' CNUM {char *n = neg_text($2); ini_add(cnum_join(n, 0, $4),3,0); free(n);}
         | '-' INUM '-' CNUM {char *n = neg_text($2); ini_add(cnum_join(n, 1, $4),3,0); free(n);}
         | '-' FNUM '+' CNUM {char *n = neg_text($2); ini_add(cnum_join(n, 0, $4),3,0); free(n);}
         | '-' FNUM '-' CNUM {char *n = neg_text($2); ini_add(cnum_join(n, 1, $4),3,0); free(n);}
         | '-' INUM {ini_add(inum_word($2),1,1);}
         | '-' FNUM {ini_add($2,2,1);}

IID    : ID                           {declare_var   ($1         );}
       | ID '=' exp                   {declare_var   ($1         ); stmt_append(stmt_assign($1, $3));}
       | ID '[' asize ']'               {declare_arr_1d($1,$3   ,-1);}
       | ID '[' asize ']' '[' asize ']' {declare_arr_2d($1,$3,$6,-1);}

// Function declaration -------------------------------------------------------

funcao : func_intro par_list ')' '{' stmt_list '}' {func_ret($1);} // $1 = func_intro's ID; walker emits everything
       | func_intro par_list ')' '{'           '}' {func_ret($1);} // an empty body, as the empty block (#108 A12)

// State-setup phase of a function declaration. Pulled into its own named
// non-terminal so the action is a clean end-action - no mid-rule sitting
// between TYPE ID '(' and par_list. declare_fun records fname / fun_parse /
// the JMP-main flag / the parameter collector reset; par_list / declare_par
// run afterwards and depend on that state being in place.
func_intro : TYPE ID '('                  {declare_fun($1,$2); $$ = $2;}
           ;

// Parameter list. par_list always reduces, even when empty - its end-action
// is the natural place to build the STMT_FUNC_HEADER (param count is final)
// and open the body's stmt_list collector. declare_par records each parameter
// id in the deferred func_params[] array; the actual SET / SET_P emits live
// in the STMT_FUNC_HEADER walker case. Arrays are not allowed as parameters.
par_list  : /* empty */                   {func_body_begin();}
          | par_items                     {func_body_begin();}
          ;

par_items : TYPE ID                       {declare_par($1,$2);}
          | par_items ',' TYPE ID         {declare_par($3,$4);}

// function and void returns
return_call : RET exp ';'                 {stmt_append(stmt_return($2  ));}
            | RET     ';'                 {stmt_append(stmt_return(NULL));}

// statement list in C --------------------------------------------------------

stmt_list: stmt_full | stmt_list stmt_full

// Every statement that can be written inside a function. There is no separate
// "statements allowed in a case" tier any more: a case body is an ordinary
// stmt_list, and `break` binds to the innermost enclosing loop OR switch via
// the break-target stack in control_flow.c (see exec_break). That single change is
// what lets a switch nest inside a case, lets a `{ }` block live in a case, and
// makes a `break` inside an if-in-a-case correctly exit the switch.
stmt_full: '{' stmt_list '}' // statement block
         |        declar     // variable declarations
         |    assignment     // expression assignment to a variable
         |    while_stmt     // while loop
         |      do_while     // do { } while () loop
         |      for_stmt     // for loop (desugared to while + init/step)
         |  if_else_stmt     // if/else
         |       std_out     // stdlib data output
         |     std_inarr     // stdlib data input into a whole array (the burst in, #260)
         |     std_cadearr   // a whole array from the partner processor (the link burst, #262)
         |      std_toma     // hands a value to the partner processor
         |      std_fout     // stdlib data output (converting to float)
         |      std_copy     // copies the value of the first argument into the second (no type checking)
         |     void_call     // subroutine call
         |   return_call     // function return
         |   switch_case     // switch/case
         |         break     // break; (innermost loop or switch)
         |      continue     // continue; (innermost loop)
         |    directive_inter     // interrupt point
         |           ';'     // empty statement: emits nothing
         |       '{' '}'     // empty block: emits nothing

// function calls -------------------------------------------------------------

void_call   : ID '(' exp_list ')' ';'  {stmt_append(vcall($1));}
func_call   : ID '(' exp_list ')'      {$$ = fcall($1);}

// Each call's arg frame opens at the FIRST reduction of its own exp_list
// (or at the empty alternative for f()), so nested calls each get their own
// frame without a mid-rule action. par_exp / par_listexp then record each
// arg's tree node onto the current top frame.
exp_list :                              {args_frame_push();}
         | exp                          {args_frame_push(); par_exp($1);}
         | exp_list ',' exp             {par_listexp($3);}

// Standard library -----------------------------------------------------------

std_out  : OUT  '(' unum ',' exp ')' ';'            {stmt_append(stmt_out($3, $5, 0));}  // data output
std_fout : FOUT '(' unum ',' exp ')' ';'            {stmt_append(stmt_out($3, $5, 1));}  // data output (converting to float)
std_in   : INN  '(' unum ')'                   {$$ = expr_stdlib(OP_STD_IN, $3, NULL, NULL);}  // data input
std_inarr: INN  '(' unum ',' ID ')' ';'        {stmt_append(stmt_in_array($3, $5));}            // a port into a whole int array, a word a clock (#260)
std_toma : TOMA  '(' unum ',' exp ')' ';'      {stmt_append(stmt_toma(link_use($3, 0), $5));}   // hands exp over link INUM
         | TOMAS '(' unum ',' exp ')' ';'      {stmt_append(stmt_toma(link_use($3, 1), $5));}   // the same, partner on my clock
std_cadearr: CADE  '(' unum ',' ID ')' ';'   {stmt_append(stmt_cade_array(link_use($3, 0), $5));}  // link INUM's words into a whole array (#262)
           | CADES '(' unum ',' ID ')' ';'   {stmt_append(stmt_cade_array(link_use($3, 1), $5));}  // the same, partner on my clock: a word a clock
std_cade : CADE  '(' unum ')'                   {$$ = expr_stdlib(OP_STD_CADE,  link_use($3, 0), NULL, NULL);}  // takes link INUM's word (int)
         | CADES '(' unum ')'                   {$$ = expr_stdlib(OP_STD_CADE,  link_use($3, 1), NULL, NULL);}  // the same, partner on my clock
std_fcade: FCADE '(' unum ')'                   {$$ = expr_stdlib(OP_STD_FCADE, link_use($3, 0), NULL, NULL);}  // takes link INUM's word (float)
         | FCADES'(' unum ')'                   {$$ = expr_stdlib(OP_STD_FCADE, link_use($3, 1), NULL, NULL);}  // the same, partner on my clock
std_fin  : FIN  '(' unum ')'                   {$$ = expr_stdlib(OP_STD_FIN, $3, NULL, NULL);}  // float input
std_pst  : PST  '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_PST, 0,  $3,   NULL);}  // clears if negative
std_abs  : ABS  '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_ABS, 0,  $3,   NULL);}  // |x|
std_sign : SGN  '(' exp  ',' exp ')'           {$$ = expr_stdlib(OP_STD_SIGN, 0,  $3,   $5  );}  // y with sign of x
std_mulh : MULH '(' exp  ',' exp ')'           {$$ = expr_stdlib(OP_STD_MULH, 0, $3,   $5  );}  // the high word of x * y (#241)
std_nrm  : NRM  '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_NRM, 0,  $3,   NULL);}  // x / NUGAIN
std_copy : COPY '(' exp  ',' ID  ')' ';'       {stmt_append(stmt_copy($3, $5));}                // void: copies x into y
std_sqrt : SQRT '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_SQRT, 0,  $3,   NULL);}  // sqrt(x)
std_atan : ATAN '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_ATAN, 0,  $3,   NULL);}  // atan(x)
std_sin  : SIN  '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_SIN, 0,  $3,   NULL);}  // sin(x)
std_cos  : COS  '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_COS, 0,  $3,   NULL);}  // cos(x)
std_tan  : TAN  '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_TAN, 0,  $3,   NULL);}  // tan(x)
std_cosh : COSH '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_COSH, 0,  $3,   NULL);}  // cosh(x)
std_sinh : SINH '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_SINH, 0,  $3,   NULL);}  // sinh(x)
std_tanh : TANH '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_TANH, 0,  $3,   NULL);}  // tanh(x)
std_exp  : EXP  '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_EXP, 0,  $3,   NULL);}  // exp(x)
std_log  : LOG  '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_LOG, 0,  $3,   NULL);}  // log(x)
std_pow  : POW  '(' exp  ',' exp ')'           {$$ = expr_stdlib(OP_STD_POW, 0,  $3,   $5  );}  // pow(x, y) = x^y
std_floor: FLOOR '(' exp ')'                   {$$ = expr_stdlib(OP_STD_FLOOR, 0,  $3,   NULL);}  // floor(x)
std_ceil : CEIL '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_CEIL, 0,  $3,   NULL);}  // ceil(x)
std_round: ROUND '(' exp ')'                   {$$ = expr_stdlib(OP_STD_ROUND, 0,  $3,   NULL);}  // round(x)
std_real : REAL '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_REAL, 0,  $3,   NULL);}  // real(comp)
std_imag : IMAG '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_IMAG, 0,  $3,   NULL);}  // imag(comp)
std_comp : COMP '(' exp  ',' exp ')'           {$$ = expr_stdlib(OP_STD_COMP, 0,  $3,   $5  );}  // complex(x, y)
std_fase : FASE '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_FASE, 0,  $3,   NULL);}  // phase(comp)
std_mod2 : MOD2 '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_MOD2, 0,  $3,   NULL);}  // |comp|^2
std_conj : CONJ '(' exp  ')'                   {$$ = expr_stdlib(OP_STD_CONJ, 0,  $3,   NULL);}  // conjugate

// if/else --------------------------------------------------------------------

if_else_stmt : if_exp stmt_full else_intro stmt_full {stmt_append(if_fim());}  // complete if/else
             | if_exp stmt_full %prec THEN           {stmt_append(if_stmt());} // if without else
if_exp       : IF '(' exp ')'                        {if_exp($3);}                  // build pending STMT_IF
else_intro   : ELSE                                  {else_stmt();}                 // close then-body, open else-body

// switch/case ----------------------------------------------------------------

switch_case   : switch_intro '{' sw_body '}' {stmt_append(end_switch());}
switch_intro  : SWITCH '(' exp ')'           {exec_switch($3);}

// The switch body is a flat sequence of case labels, the default label and
// statements, in any order -- the C model (a label is just a marker, not a
// container). case_test / defaut_test append a CASE_LABEL / DEFAULT_LABEL node;
// the codegen (STMT_SWITCH walker) builds a dispatch block from the labels and
// lays the bodies out contiguously, so a case without `break` falls through to
// the next (real C fall-through) and an empty case stacks onto the following
// one. `break` is an ordinary stmt_full, resolved to this switch by the
// break-target stack.
sw_body       : /* empty */
              | sw_body case_label
              | sw_body default_label
              | sw_body stmt_full

case_label    : CASE INUM ':' {case_test(inum_word($2),TY_INT);}
              | CASE FNUM ':' {case_test($2,TY_FLOAT);}

default_label : DEFAULT   ':' {defaut_test();}

// while ----------------------------------------------------------------------

while_stmt  : while_exp stmt_full {stmt_append(while_stmt());}
while_exp   : while_intro '(' exp ')' {while_expexp($3);}
while_intro : WHILE               {while_expp();}
break      : BREAK ';'                     {stmt_append(exec_break());}
continue   : CONTINUE ';'                  {stmt_append(exec_continue());}

// do { body } while (cond);  -- do_intro opens the loop (labels/break/continue
// stacks + body list) before the body, so break/continue inside bind correctly;
// do_finish takes the bottom-tested condition and returns the STMT_DO.
do_while    : do_intro stmt_full WHILE '(' exp ')' ';' {stmt_append(do_finish($5));}
do_intro    : DO                          {do_open();}

// for -----------------------------------------------------------------------
//
// for (init; cond; step) body  desugars at parse-time into:
//     init;
//     while (cond) { body; step; }
//
// for_init_clause / for_step_clause stash their stmt_node into static state
// in control_flow.c (for_init_set / for_step_set). for_intro reads the cond and
// pulls the stashed init/step into the pending stmt_while's then_body /
// else_body slots so nested fors can each carry their own. for_finish
// closes the body block, appends step at its tail, attaches the body to
// the partial while, appends init to the parent stmt_list, and returns
// the while_node which the rule's end-action appends right after init.

for_stmt        : for_intro stmt_full                  {stmt_append(for_finish());}
for_intro       : FOR '(' for_init_clause ';' exp ';' for_step_clause ')' {for_open($5);}

for_init_clause : /* empty */                          {for_init_set(NULL);}
                | ID  '=' exp                          {for_init_set(stmt_assign($1, $3));}
                | TYPE ID '=' exp                      {declare_var($2); for_init_set(stmt_assign($2, $4));}

for_step_clause : /* empty */                          {for_step_set(NULL);}
                | ID  '=' exp                          {for_step_set(stmt_assign($1, $3));}
                | ID PPLUS                             {for_step_set(stmt_pplus($1, NULL, NULL, 0       ));}
                | ID MMINUS                            {for_step_set(stmt_pplus($1, NULL, NULL, STEP_DEC));}
                | PPLUS  ID                            {for_step_set(stmt_pplus($2, NULL, NULL, 0       ));}
                | MMINUS ID                            {for_step_set(stmt_pplus($2, NULL, NULL, STEP_DEC));}
                | ID OPASSIGN exp                      {for_step_set(stmt_opassign($1, $2, $3));}

// assignments ----------------------------------------------------------------

           // standard assignment
assignment : ID  '=' exp ';'                          {stmt_append(stmt_assign($1, $3));}
           // increment and decrement, postfix or prefix (one statement: the same)
           | ID                          PPLUS  ';'   {stmt_append(stmt_pplus($1, NULL, NULL, 0       ));}
           | ID  '[' exp ']'             PPLUS  ';'   {stmt_append(stmt_pplus($1, $3,   NULL, 0       ));}
           | ID  '[' exp ']' '[' exp ']' PPLUS  ';'   {stmt_append(stmt_pplus($1, $3,   $6  , 0       ));}
           | ID                          MMINUS ';'   {stmt_append(stmt_pplus($1, NULL, NULL, STEP_DEC));}
           | ID  '[' exp ']'             MMINUS ';'   {stmt_append(stmt_pplus($1, $3,   NULL, STEP_DEC));}
           | ID  '[' exp ']' '[' exp ']' MMINUS ';'   {stmt_append(stmt_pplus($1, $3,   $6  , STEP_DEC));}
           | PPLUS  ID                          ';'   {stmt_append(stmt_pplus($2, NULL, NULL, 0       ));}
           | PPLUS  ID '[' exp ']'              ';'   {stmt_append(stmt_pplus($2, $4,   NULL, 0       ));}
           | PPLUS  ID '[' exp ']' '[' exp ']'  ';'   {stmt_append(stmt_pplus($2, $4,   $7  , 0       ));}
           | MMINUS ID                          ';'   {stmt_append(stmt_pplus($2, NULL, NULL, STEP_DEC));}
           | MMINUS ID '[' exp ']'              ';'   {stmt_append(stmt_pplus($2, $4,   NULL, STEP_DEC));}
           | MMINUS ID '[' exp ']' '[' exp ']'  ';'   {stmt_append(stmt_pplus($2, $4,   $7  , STEP_DEC));}
           // compound assignment (#208): x op= e is x = x op (e)
           | ID                          OPASSIGN exp ';' {stmt_append(stmt_opassign      ($1, $2, $3));}
           | ID  '[' exp ']'             OPASSIGN exp ';' {stmt_append(stmt_opassign_array($1, $3, NULL, $5, $6));}
           | ID  '[' exp ']' '[' exp ']' OPASSIGN exp ';' {stmt_append(stmt_opassign_array($1, $3, $6  , $8, $9));}
           // regular array
           | ID  '[' exp ']'  '='     exp ';'         {stmt_append(stmt_array_assign($1, $3, NULL, $6, 0));}
           // reversed array
           | ID  '[' exp ')'  '='     exp ';'         {stmt_append(stmt_array_assign($1, $3, NULL, $6, 1));}
           // 2D array
           | ID  '[' exp ']' '[' exp ']' '=' exp ';'  {stmt_append(stmt_array_assign($1, $3, $6,   $9, 0));}
           // linear algebra with Dirac notation: a vector or matrix receives an expression
           | ID '#' exp ';'                                      {stmt_append(stmt_dirac      ($1, $3));}            // A # |B|a>, a # |b> + c|d>, ...
           | ID '#' exp '-' '>' DBAR ID BRA ';'                  {stmt_append(stmt_dirac_shift($1, $3, $7));}        // a # c -> |a>

// expressions ----------------------------------------------------------------

exp:       terminal                           {$$ = $1;}
         // arrays
         | ID '[' exp ']'                     {$$ = expr_array_index(v_table[$1].type, $1, 0, $3, NULL);}
         | ID '[' exp ')'                     {$$ = expr_array_index(v_table[$1].type, $1, 1, $3, NULL);}
         | ID '[' exp ']' '[' exp ']'         {$$ = expr_array_index(v_table[$1].type, $1, 0, $3, $6  );}
         // std library that returns values
         | std_in                             {$$ = $1;}
         | std_fin                            {$$ = $1;}
         | std_cade                           {$$ = $1;}
         | std_fcade                          {$$ = $1;}
         | std_pst                            {$$ = $1;}
         | std_abs                            {$$ = $1;}
         | std_sign                           {$$ = $1;}
         | std_mulh                           {$$ = $1;}
         | std_nrm                            {$$ = $1;}
         | std_sqrt                           {$$ = $1;}
         | std_atan                           {$$ = $1;}
         | std_sin                            {$$ = $1;}
         | std_cos                            {$$ = $1;}
         | std_tan                            {$$ = $1;}
         | std_cosh                           {$$ = $1;}
         | std_sinh                           {$$ = $1;}
         | std_tanh                           {$$ = $1;}
         | std_exp                            {$$ = $1;}
         | std_log                            {$$ = $1;}
         | std_pow                            {$$ = $1;}
         | std_floor                          {$$ = $1;}
         | std_ceil                           {$$ = $1;}
         | std_round                          {$$ = $1;}
         | std_real                           {$$ = $1;}
         | std_imag                           {$$ = $1;}
         | std_comp                           {$$ = $1;}
         | std_fase                           {$$ = $1;}
         | std_mod2                           {$$ = $1;}
         | std_conj                           {$$ = $1;}
         // function call
         | func_call                          {$$ = $1;}
         // null operators
         |    '(' exp ')'                     {$$ = $2;}
         |    '+' exp                         {$$ = $2;}
         // unary operators
         |    '-' exp                         {$$ = expr_minus($2);}            // -2i: one comp literal
         // -128 at 8 bits: 128 does not fit the word, so the lexer gives it
         // as a DIMIN, a value only here (and in a brace list)
         |    '-' DIMIN                       {$$ = expr_unop(OP_NEG, expr_lit(TY_INT, $2));}
         |    '!' exp                         {$$ = expr_unop(OP_LIN, $2);}
         |    '~' exp                         {$$ = expr_unop(OP_INV, $2);}
         // ++ and --: postfix gives the old value, prefix (STEP_PRE) the new
         | ID                         PPLUS   {$$ = expr_pplus(v_table[$1].type, $1, NULL, NULL, 0       );}
         | ID '[' exp ']'             PPLUS   {$$ = expr_pplus(v_table[$1].type, $1, $3,   NULL, 0       );}
         | ID '[' exp ']' '[' exp ']' PPLUS   {$$ = expr_pplus(v_table[$1].type, $1, $3,   $6  , 0       );}
         | ID                         MMINUS  {$$ = expr_pplus(v_table[$1].type, $1, NULL, NULL, STEP_DEC);}
         | ID '[' exp ']'             MMINUS  {$$ = expr_pplus(v_table[$1].type, $1, $3,   NULL, STEP_DEC);}
         | ID '[' exp ']' '[' exp ']' MMINUS  {$$ = expr_pplus(v_table[$1].type, $1, $3,   $6  , STEP_DEC);}
         | PPLUS  ID                          {$$ = expr_pplus(v_table[$2].type, $2, NULL, NULL, STEP_PRE           );}
         | PPLUS  ID '[' exp ']'              {$$ = expr_pplus(v_table[$2].type, $2, $4,   NULL, STEP_PRE           );}
         | PPLUS  ID '[' exp ']' '[' exp ']'  {$$ = expr_pplus(v_table[$2].type, $2, $4,   $7  , STEP_PRE           );}
         | MMINUS ID                          {$$ = expr_pplus(v_table[$2].type, $2, NULL, NULL, STEP_PRE | STEP_DEC);}
         | MMINUS ID '[' exp ']'              {$$ = expr_pplus(v_table[$2].type, $2, $4,   NULL, STEP_PRE | STEP_DEC);}
         | MMINUS ID '[' exp ']' '[' exp ']'  {$$ = expr_pplus(v_table[$2].type, $2, $4,   $7  , STEP_PRE | STEP_DEC);}
         // shift operators
         | exp  SHIFTL exp                    {$$ = expr_binop(OP_SHL, $1, $3);}
         | exp  SHIFTR exp                    {$$ = expr_binop(OP_SHR, $1, $3);}
         | exp SSHIFTR exp                    {$$ = expr_binop(OP_SSHR, $1, $3);}
         // bitwise operators
         | exp   '&'   exp                    {$$ = expr_binop(OP_AND, $1, $3);}
         | exp   '|'   exp                    {$$ = expr_binop(OP_OR, $1, $3);}
         | exp   '^'   exp                    {$$ = expr_binop(OP_XOR, $1, $3);}
         // arithmetic operators
         | exp   '%'   exp                    {$$ = expr_binop(OP_MOD, $1, $3);}
         | exp   '+'   exp                    {$$ = expr_addsub(OP_ADD, $1, $3);}  // 3 + 2i: one comp literal
         | exp   '-'   exp                    {$$ = expr_addsub(OP_SUB, $1, $3);}
         | exp   '*'   exp                    {$$ = expr_binop(OP_MUL, $1, $3);}
         | exp   '/'   exp                    {$$ = expr_binop(OP_DIV, $1, $3);}
         // true/false operators
         | exp  LAN    exp                    {$$ = expr_binop(OP_LAN, $1, $3);}
         | exp  LOR    exp                    {$$ = expr_binop(OP_LOR, $1, $3);}
         | exp   '<'   exp                    {$$ = expr_binop(OP_LT, $1, $3);}
         | exp   '>'   exp                    {$$ = expr_binop(OP_GT, $1, $3);}
         | exp  EQU    exp                    {$$ = expr_binop(OP_EQ, $1, $3);}
         | exp  GREQU  exp                    {$$ = expr_binop(OP_GE, $1, $3);}
         | exp  LESEQ  exp                    {$$ = expr_binop(OP_LE, $1, $3);}
         | exp  DIF    exp                    {$$ = expr_binop(OP_NE, $1, $3);}
         // Dirac notation: a term, and the product by juxtaposition
         | dirac                              {$$ = $1;}
         | exp dirac %prec JUXT               {$$ = expr_dirac_prod($1, $2);}
         // a bar and a name that is not an array, closed as a ket: say so
         // instead of a syntax error
         |     '|' ID BRA                     {dirac_not_vector($2); $$ = NULL;}
         | exp '|' ID BRA                     {dirac_not_vector($3); $$ = NULL;}
         | dchain '|' ID BRA                  {dirac_not_vector($3); $$ = NULL;}  // <a|q>, |M|q>

// a Dirac term: a chain of names between bars (dchain), |I|, |0> or |in(p)>
dirac    : dchain BRA                         {$$ = dirac_close($1, 1);}
         | dchain '|'                         {$$ = dirac_close($1, 0);}
         | EYE                                {$$ = expr_dirac_const(DIRAC_EYE);}
         | VZERO                              {$$ = expr_dirac_const(DIRAC_ZERO);}
         | KETIN                              {$$ = expr_dirac_in($1);}

dchain   : DBAR ID                            {$$ = dirac_open(0, $2);}
         | KET  ID                            {$$ = dirac_open(1, $2);}
         | dchain DBAR ID                     {$$ = dirac_push($1, $3);}

// terminals used in reductions for expressions -------------------------------
// Pure tree-construction: no emit, no walker call. The expression is emitted
// with its statement when the walker reaches it after the parse.

         // constants
terminal : INUM                               {$$ = expr_lit(TY_INT, inum_word($1));}
         // a hex, octal or binary literal with the sign bit set is a negative
         // int, as in C: the negation of its magnitude (literals stay positive);
         // the most negative one, whose magnitude does not fit, is -max - 1
         | NINUM                              {$$ = expr_unop(OP_NEG, expr_lit(TY_INT, $1));}
         | NIMIN                              {$$ = expr_binop(OP_SUB, expr_unop(OP_NEG, expr_lit(TY_INT, $1)),
                                                               expr_lit(TY_INT, lex_inum("1")));}
         | FNUM                               {$$ = expr_lit(TY_FLOAT, $1);}
         | CNUM                               {$$ = expr_lit(TY_CCONST, $1);}
         // variables
         | ID                                 {$$ = expr_var(v_table[$1].type, $1);}

%%

// program entry point
int main(int argc, char *argv[])
{
    console_utf8();                 // the PT messages are UTF-8 (Windows console)
    parse_lang_flag(&argc, argv);   // --lang=en|pt (removes it from argv)

    cli_args a;
    cli_parse(argc, argv, &a);      // parses the named options (or exits with usage)

    cfg.prname = a.name;                // the processor takes the source file's name
    parse_init(a.input, a.proc_dir, a.macros_dir, a.temp_dir,
               a.array_sim ? "1" : "0"); // initializes the parser and global variables
    yyparse   ();                       // here the magic happens!!
    parse_end (a.proc_dir);             // finalizes the parser

    // final message
    printf(MSG_OK_CMM_DONE);
    sarif_done();

    return 0;
}

// bison syntax error
void yyerror (char const *s)
{
    if (yychar == DIMIN) inum_overflow();   // 128 at 8 bits, not after a minus
    if (strcmp(s, "memory exhausted") == 0) fatal(MSG_ERR_TOO_DEEP, pctx.line_num+1);   // bison's stack (#108 A14)
    fatal(MSG_ERR_SYNTAX, pctx.line_num+1);
}
