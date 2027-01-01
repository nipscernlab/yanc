// ----------------------------------------------------------------------------
// what goes from block to block: the accumulator and the stack ----------------
// ----------------------------------------------------------------------------

#ifndef LEAN_FLOW_H
#define LEAN_FLOW_H

extern int has_acc, has_stk, has_ret;
extern int *sk_at;
extern int sk_fixed, sk_max;

int thread_of(int b);
void need(int n);
void analyse(void);
int find_params(void);
void find_depth(void);

#endif // LEAN_FLOW_H
