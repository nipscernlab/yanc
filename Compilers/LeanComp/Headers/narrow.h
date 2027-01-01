// ----------------------------------------------------------------------------
// the bits something reads, and what that saves -------------------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_NARROW_H
#define LEAN_NARROW_H

extern int *nd_bits; // by node
extern int *sk_bits; // by word of the stack, when each has its place
extern int *t_bits;  // by register of a value that crosses a step
extern char *t_sg;   // the register's top bit is the sign

void fuse_sums(void);
int abits(int a);
void find_reads(void);
void join_vars(void);
int aw_of(int a);
int op_width(int n, int w);

#endif // LEAN_NARROW_H
