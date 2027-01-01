// ----------------------------------------------------------------------------
// the options of the command line, set by main (leancomp.c) -------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_OPTIONS_H
#define LEAN_OPTIONS_H

extern int SIZE;     // --size: the smallest circuit, not the fastest
extern double CHAIN; // --chain; 0: 6, or 5 with #CKSTEP
extern int ROTATE;   // --no-rotate turns it off
extern int NARROW;   // --no-narrow turns it off
extern int MEASURE;  // --no-measure: no Yosys run
// --report: the file for these numbers as JSON, which the API of yanc reads
extern const char *REPORT;

#endif // LEAN_OPTIONS_H
