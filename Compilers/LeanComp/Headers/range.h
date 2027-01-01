// ----------------------------------------------------------------------------
// the values a variable takes, and the bits they need -------------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_RANGE_H
#define LEAN_RANGE_H

#include "util.h"

typedef struct {
    i64 lo, hi;
} Iv; // lo > hi: no value yet

extern int *v_bits; // by variable: the bits of its register (0: the whole word)
extern Iv *nd_iv;   // by node: the values it takes (NULL: not known)
extern int *a_bits; // by array: the bits of its words (0: the whole word)
extern char *a_neg; // the word's top bit is the sign
// the register lacks bits of the value: nobody who reads the variable wants them
extern char *v_cut;
extern char *v_neg; // the register's top bit is the sign: it fills the word above

Iv iv_c(i64 v);
int iv_none(Iv a);
int iv_bits(i64 v);
int w_bits(u64 v);
int iv_width(Iv a);
Iv iv_op2(int op, Iv a, Iv b);
void find_bits(void);
int iv_of(int n);

#endif // LEAN_RANGE_H
