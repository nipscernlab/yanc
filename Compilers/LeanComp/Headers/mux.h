// ----------------------------------------------------------------------------
// what the states share: the selections and the registers ---------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_MUX_H
#define LEAN_MUX_H

// A value picked by the state, as an OR of one term a state:
// ({w{st == S}} & value), the form of SAPHO's own muxes (docs/design/README.md).
// A state with no term gives 0, so no input is left at don't care, the test
// of a state is shared by every mux that has it, and a synthesizer packs the
// terms three to a 6-input LUT. Past a dozen terms the OR is cut into wires of
// a dozen each: one expression of 4,000 terms was more than Icarus would parse.
typedef struct {
    int blk, step; // where the value is used: the block and its step
    int n1, n2;    // the nodes given there (or an N_ code below)
    int st;        // the state of that step
    int burst;     // 1: while the burst has words left; 2: when its link gives a word
    int e;         // that burst's effect
    int inv;       // the second one is subtracted
} Site;

enum {
    N_BPTR = -2,
    N_IN = -3,
    N_CADW = -4
}; // in place of a node: the burst's pointer, the input pins, the word on a link (of effect e)

enum { M_N1, M_N2, M_CODE, M_ONE, M_CIN };

extern char *absorbed;    // by block: it takes no state (--size)
extern int BPW, BCW;      // the bits of the bursts' pointer and count
extern int mux_n;         // the group wires made so far
extern int MAW, MBW, AAW; // the bits of the multiplier's two sides, and of the adder
// what the circuit has: registers of values that cross a step, bits of variables, arrays and their
// bits
extern int n_temps, n_vars, n_arr_used, n_arr_bits;

void find_absorbed(void);
void go_to(int t, int from);
const char *low_bits(int n, int step, int w);
void put_var(int e, int s);
int out_width(void);
void leave_to(int b, int from);
const char *wait_end(int waits);
void burst_bits(void);
void mux(const char *lhs, const char *pre, int w, Site *s, int ns, int which, int addr_bits);
int site_cmp(Site *a, int na, int blk, int step, int n1);
void mul_order(int n, int *a, int *b);
int mul_seen(int b, int n);
void mul_widths(void);
void share_temps(void);

#endif // LEAN_MUX_H
