// ----------------------------------------------------------------------------
// step 5: the Verilog's words: literals, names, expressions -------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_VERILOG_H
#define LEAN_VERILOG_H

#include <stdio.h>
#include "util.h"

enum { CAP = 512 };

extern FILE *fo;
extern int dry; // the first pass: only finds which nodes need a register
extern int STW; // bits of the state
extern int n_states;
extern char *cap;
extern int *wire_of;

void P(const char *fmt, ...);
int state_of(int b, int step);
const char *lit(u64 w);
const char *ref(int n, int s);
void node_expr(int n);

#endif // LEAN_VERILOG_H
