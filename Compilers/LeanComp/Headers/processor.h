// ----------------------------------------------------------------------------
// the processor read: its parameters, its two memories ------------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_PROCESSOR_H
#define LEAN_PROCESSOR_H

#include "util.h"

#define BIT(m, k) ((int)(((m) >> (k)) & 1))

// a word, up to 64 bits, is held in a u64 with the bits above it at zero; sx is
// its signed value, and wd the word of a value (an i128 where 64 bits may not do)
typedef __int128 i128;

extern int NU, NBOPER, MDATAS, MINSTS, SDEPTH, DDEPTH;
extern int FFTSIZ, ITRADD, PIPELN, CKSTEP, NLINK, NBMANT, NBEXPO, FROUND;
extern i64 NUGAIN;
extern u64 TOMS, CADS, LSYNC; // the links (bit k: link k), from the top
extern int PIN_TMB, PIN_CDB;  // the top has the link bursts' pins (toma_vld, cade_vld_k)
extern int NIN, NOUT;         // input and output ports of the top (0: the top has no such pins)
extern u64 MASK;
extern u64 *imem, *dmem;
extern char *prname, *prdir; // the processor's name and folder

int vparam(const char *text, const char *name, long *v);
u64 vbits(const char *text, const char *name);
int vport(const char *text, const char *pin);
u64 *read_mif(const char *path, int *count);
i64 sx(u64 w);
u64 wd(i128 v);

#endif // LEAN_PROCESSOR_H
