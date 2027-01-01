// ----------------------------------------------------------------------------
// SAPHO's Verilog copied into a file, and the processor in one file -----------
// ----------------------------------------------------------------------------

#ifndef LEAN_SINGLE_H
#define LEAN_SINGLE_H

extern const char *SUF; // the suffix of what is being written: lean, or single

void copy_ula(void);
void emit_single(void);
void copy_step(void);

#endif // LEAN_SINGLE_H
