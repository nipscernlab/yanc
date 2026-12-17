// ----------------------------------------------------------------------------
// variable declaration -------------------------------------------------------
// ----------------------------------------------------------------------------

#ifndef CMM_DATA_DECLAR_H
#define CMM_DATA_DECLAR_H

#include "ast.h"   // expr / expr_node / stmt_node
#include "context.h"

// ----------------------------------------------------------------------------
// standard declarations ------------------------------------------------------
// ----------------------------------------------------------------------------
// Public entries do the parse-time v_table updates (so subsequent declarations
// can resolve this var) and defer the `#array` directive emit through a
// stmt_node so it lands in source order with the surrounding deferred stmts.

void declare_var   (int id);                                          // variable declaration
void declare_arr_1d(int id_var , int id_arg,           int id_fname); // 1D array declaration
void declare_arr_2d(int id_var , int id_x  , int id_y, int id_fname); // 2D array declaration

// arrays initialized between braces, `int v[4] = {1, 2, 3};`: the grammar
// hands each value over (ini_add: the token's v_table id, its kind 1 int /
// 2 float / 3 comp, a leading minus) and marks the rows of a 2D list
// (ini_row_open / ini_row_close); the declaration takes them all
void ini_add      (int id, int kind, int neg);
void ini_row_open (void);
void ini_row_close(void);
void declare_arr_1d_ini(int id_var, int id_arg);
void declare_arr_2d_ini(int id_var, int id_x, int id_y);

// Walker-time helpers used by the STMT_DECLAR_ARR_* walker cases in ast.c.
// Emit only the `#array` directive(s) (plus arr_size LOD/SET for 2D). The
// v_table is already populated by the parse-time half.
void declare_arr_1d_emit(int id_var, int id_arg, int id_fname);
void declare_arr_2d_emit(int id_var, int id_x, int id_y, int id_fname);

// ----------------------------------------------------------------------------
// array declarations initialized with Dirac notation -------------------------
// ----------------------------------------------------------------------------

void declare_dirac (int id_name, int id_N  , expr_node *rhs         ); // e.g. float a[4] # |B|a>;

// ----------------------------------------------------------------------------
// local arrays that share memory (#234, #236) --------------------------------
// ----------------------------------------------------------------------------
// A local array of a function other than main, with neither static nor const,
// lives only during the call (arr_temp). The walker hands each one to ovl_add
// instead of writing its #array, and every line it writes to ovl_note; once
// the walk is over, ovl_finish puts them in one area, __ovl, where two arrays
// take the same words when they are never in use at the same time.

int  arr_temp  (int id);                  // 1: the array lives only during its function's call
void ovl_add   (int id_var, int size);    // the walker met such an array (size: its words)
void ovl_note  (const char *text);        // every line the walker writes: accesses, loops, calls (#236)
void ovl_finish(const char *asm_file);    // __ovl and its #arrayo lines, after #PRNAME

#endif // CMM_DATA_DECLAR_H
