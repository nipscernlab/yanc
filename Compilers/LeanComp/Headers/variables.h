// ----------------------------------------------------------------------------
// a word of the memory that holds several variables ---------------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_VARIABLES_H
#define LEAN_VARIABLES_H

#include "util.h"

#define AT(m, b, x) m[(size_t)(b) * (size_t)nsc + (size_t)(x)]

extern int NVARS, *v_orig;
extern int *sc_var, nsc;
extern char *lv_in, *lv_ou;

void live_free(void);
void live_vars(int nx, int split);
void need_again(void);
void find_subs(void);
void split_vars(void);
int is_reg(int x);
u64 v_init(int x);

#endif // LEAN_VARIABLES_H
