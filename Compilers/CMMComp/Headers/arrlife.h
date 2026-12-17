// ----------------------------------------------------------------------------
// the life of arrays and the area the temporary ones share (#234, #236) ------
// ----------------------------------------------------------------------------
// A local array of a function other than main, with neither static nor const,
// lives only during the call (arr_temp, data_declar.c). The walker hands each
// one to ovl_add instead of writing its #array, every line it writes to
// ovl_note, and the two ends of every loop to arrlife_loop_begin/_end. Once
// the walk is over, ovl_finish works out, element by element, where each such
// array and each global array is in use, and gives a temporary array words
// that nothing else needs while it is in use: inside a global that is dead
// then, or in __ovl, a new area. docs/design/local-arrays.md says why.

#ifndef CMM_ARRLIFE_H
#define CMM_ARRLIFE_H

#include "ast.h"   // stmt_node

void ovl_add   (int id_var, int size);    // the walker met a temporary array (size: its elements)
void ovl_note  (const char *text);        // every line the walker writes: accesses, jumps, calls
void ovl_finish(const char *asm_file);    // the words of each temporary array, in the .asm

void arrlife_loop_begin(stmt_node *n);    // the walker starts a while or a for
void arrlife_loop_end  (stmt_node *n);    // and has written it all

#endif // CMM_ARRLIFE_H
