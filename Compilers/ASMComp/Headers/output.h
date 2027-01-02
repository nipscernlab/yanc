// ----------------------------------------------------------------------------
// the files asmcomp writes ---------------------------------------------------
// ----------------------------------------------------------------------------

#ifndef OUTPUT_H
#define OUTPUT_H

#include <stdio.h>

FILE *out_open(const char *path); // creates the file; an error stops asmcomp

// closes it, and stops asmcomp if something did not reach the disk; what is the
// path, for the message
void out_close(FILE *f, const char *what);

#endif
