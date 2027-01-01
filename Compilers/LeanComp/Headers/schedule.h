// ----------------------------------------------------------------------------
// step 4: the steps of a block ------------------------------------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_SCHEDULE_H
#define LEAN_SCHEDULE_H

#include "isa.h"

// with #CKSTEP, the slowest operation of the arithmetic unit (0: each its own)
extern double unit_cost;
extern int has_mul, has_mlh, has_burst;
extern char ula_has[NOPCODES + 8]; // the unit's operations the circuit uses
extern int has_ula;
extern int has_add;

int add_shared(int n);
void start_schedule(void);
void schedule(int b);

#endif // LEAN_SCHEDULE_H
