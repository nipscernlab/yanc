// ----------------------------------------------------------------------------
// steps 1 and 2: the blocks, and each run symbolically ------------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_BLOCKS_H
#define LEAN_BLOCKS_H

// the arguments the caller writes straight to their parameters (blocks.c)
extern int **par_x, *par_n, *par_acc, *par_of;

void make_blocks(void);
void start_run(void);
void run_block(int b);
void scan_data(void);

#endif // LEAN_BLOCKS_H
