// ----------------------------------------------------------------------------
// the program as a graph: nodes, effects, blocks ------------------------------
// ----------------------------------------------------------------------------

#ifndef LEAN_GRAPH_H
#define LEAN_GRAPH_H

#include "util.h"

enum { K_CONST, K_VAR, K_ACCIN, K_STKIN, K_IN, K_CAD, K_BWORD, K_ARD, K_OP1, K_OP2 };

typedef struct {
    int k, op;
    int a, b; // the operands (nodes; -1: none). K_ARD: a is the index
    u64 val; // K_CONST: the word; K_VAR: the address; K_STKIN: words below the top; K_IN: the port;
             // K_CAD: the link
    int arr, ver;   // K_ARD: the array, and how many writes of it came before
    int need;       // something the block leaves depends on it
    int step;       // the step its value is there
    int astep;      // K_ARD of a registered memory: the step its address is given
    double t;       // its delay inside the step
    int temp;       // read in a later step: it has a register
    int treg, last; // which one (the registers are shared), and the last step that reads it
    int alias;      // a variable that gets this value (-1: none)
} Node;

enum { E_VARW, E_AWR, E_IN, E_OUT, E_TOM, E_CAD, E_BOT, E_BIN, E_TMB, E_CDB };

typedef struct {
    int k;
    int pos;      // the nodes there were when it happened: its place in the block
    int at;       // E_VARW: the address; E_AWR: the array; E_OUT: the port; E_TOM, E_CAD: the link
    int wstep;    // E_TOM, E_CAD: the step that waits for the partner; E_BOT, E_BIN: the step the
                  // burst runs in
    int arr, aux; // E_BOT, E_BIN: the array (idx: its first word, val: how many); E_BIN: the node
                  // of the last word read
    int idx, val; // nodes
    int step;
    int live; // E_VARW: the last write of the variable in the block, and the variable is read
    int ins;  // the instruction
} Eff;

enum { T_FALL, T_JMP, T_COND, T_CALL, T_RET };

typedef struct {
    int first, last;    // instructions
    int n0, n1, e0, e1; // its nodes and effects
    int term, target, next, cond, condz;
    int accin, accout; // nodes (-1: the accumulator is not read; accout == accin: not written)
    int npop;          // words taken from the stack as it was at the start
    int *push, npush;  // words left on it at the end (nodes), bottom first
    int reach, live_in, live_out;
    int nsteps, s0; // its steps, and the state of the first
    int thread;     // an empty block: the block a jump to it really goes to
} Blk;

extern Node *nodes;
extern int nnode;
extern Eff *effs;
extern int neff;
extern Blk *blks;
extern int nblk;
extern int *blk_at; // by instruction: the block that starts there (-1)
extern int cur_blk;

int new_node(int k, int op, int a, int b, u64 val, int arr, int ver);
int n_const(u64 w);
int is_const(int n, u64 v);
int n_op2(int op, int a, int b);
int n_op1(int op, int x);
void new_eff(int k, int at, int idx, int val, int ins);

#endif // LEAN_GRAPH_H
