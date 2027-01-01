// ----------------------------------------------------------------------------
// the data memory: arrays, variables, constants -------------------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_MEMORY_H
#define LEAN_MEMORY_H

typedef struct {
    int base, size;
    char *name;
    int written; // some instruction writes a word of it
    int async;   // read with no register (a small memory)
    int used;    // some instruction of the circuit reads or writes it
} Arr;

extern Arr *arrs;
extern int narr;
extern int *arr_of;         // by data address: its array, -1 for a scalar
extern char *v_written;     // by data address: a scalar some instruction writes
extern char *v_read;        // ... some instruction reads
extern int *ptr_ins, n_ptr; // the instructions that reach the memory through a pointer
// by instruction: the data address its constant offset is added to (-1: none)
extern int *base_of;

void read_map(const char *path);

#endif // LEAN_MEMORY_H
