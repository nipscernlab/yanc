#ifndef CK_STEP_H
#define CK_STEP_H

// ----------------------------------------------------------------------------
// the counted step (#CKSTEP n, #270, docs/design/counted-step.md) -------------
// ----------------------------------------------------------------------------

#include <stdio.h>

#define CK_STEP_MAX 16

// the clocks a step may take: 1 (no step), or 3 to CK_STEP_MAX
int  ck_step_ok (int n);

// the timing constraint, as an attribute of the module that follows it in f:
// inst is the instance that holds core, hold, oreg and rq; req, whether the
// program reads a port
void ck_step_sdc(FILE *f, const char *inst, int n, int req);

#endif
