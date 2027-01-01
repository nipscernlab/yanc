// ----------------------------------------------------------------------------
// the delay line as a circular buffer -----------------------------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_ROTATE_H
#define LEAN_ROTATE_H

#include "util.h"

extern int *rot_dir, *rot_arr, *rot_k, *rot_exit;
extern u64 *rot_final;
extern int n_rot;

int base_var(int a);
void find_rot(void);

#endif // LEAN_ROTATE_H
