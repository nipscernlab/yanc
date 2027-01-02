// ----------------------------------------------------------------------------
// leancomp -- the dedicated circuit of a SAPHO program (#266) ------------------
// ----------------------------------------------------------------------------
// It reads the processor asmcomp generated -- the parameters of <name>.sv, the
// two memories and data_map.txt (where each array is) -- and writes
// <name>_lean.sv: a state machine with the registers, the memories and the
// operators the program needs, and no processor. Each output port receives
// the same values in the same order, and each input port is read the same
// number of times in the same order; the cycles between them change.
//
// What each instruction does is Scripts/iss/sapho_iss.c's, which comes from
// Compilers/common/isa.tsv. The steps:
//
//   1. decode the instruction memory, cut it into blocks at the jumps;
//   2. run each block symbolically: the accumulator, the data stack and the
//      variables become a graph of operations, and what is left are the
//      block's effects (a variable written, an array word written, an input
//      read, an output, a word on a link, a burst) and its jump;
//   3. find the arrays the program only shifts, which become circular
//      buffers, and the bits each variable needs;
//   4. give each operation a step of its block: operations chain in one
//      step while their delay fits (--chain), an array has one read and one
//      write a step, the multiplier and SAPHO's arithmetic unit (the float
//      operations and the divisions) one operation a step, the inputs and
//      outputs keep their order, one a step, and a wait for a link or a
//      burst has a step to itself;
//   5. write the Verilog: a state per step.
//
// With --size the circuit is the smallest instead of the fastest
// (docs/design/lean-circuit.md, "The smallest circuit"): one adder for the
// wide sums, start + A x B in one operation, every array read through a
// register, registers shared by variables never in use together, and a state
// that only loads constants done by the ones that go to it.
//
// ASSUMED: an array index stays inside its array, and a pointer inside the
// object whose address was taken. The processor has one data memory, so an
// index past the end reaches the next variable; here each array is a memory
// of its own, and what pointers reach is another.
//
// The Verilog is written in a small fixed subset (wires with one expression,
// registers, one clocked block with a case, trees of ternaries by state), so
// that another tool can turn it into VHDL: vhdlcomp (docs/design/vhdl.md),
// which stops at what it does not know, so a new construct here is one there.
//
// This file has the command line and the order of the steps. The steps are in
// blocks.c (1 and 2), rotate.c, flow.c, variables.c, range.c and narrow.c (3),
// schedule.c (4) and circuit.c (5), which writes with verilog.c and mux.c. What
// they work on is in processor.c, isa.c, memory.c and graph.c. testbench.c,
// single.c (--single) and report.c write the rest.
// ----------------------------------------------------------------------------

#include "../Headers/blocks.h"
#include "../Headers/circuit.h"
#include "../Headers/flow.h"
#include "../Headers/graph.h"
#include "../Headers/isa.h"
#include "../Headers/memory.h"
#include "../Headers/mux.h"
#include "../Headers/narrow.h"
#include "../Headers/options.h"
#include "../Headers/processor.h"
#include "../Headers/range.h"
#include "../Headers/report.h"
#include "../Headers/rotate.h"
#include "../Headers/schedule.h"
#include "../Headers/single.h"
#include "../Headers/testbench.h"
#include "../Headers/util.h"
#include "../Headers/variables.h"
#include "../Headers/verilog.h"
#include "../Headers/messages.h"
#include "../../yanc_version.h"
#include "../../common/yanc_lang.h"
#include "../../common/console_utf8.h"
#include "../../common/sarif.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int async_given = 0; // --async was in the command
static int ASYNC_MAX = 32;  // --async: the largest memory read with no register
static int single = 0;      // --single: the processor itself in one file
static const char *sarif;   // --sarif: the file for the messages
int SIZE = 0;
double CHAIN = 0;
int ROTATE = 1;
int NARROW = 1;
int MEASURE = 1;
const char *REPORT;

// the command line: the options, and the processor's .sv, which it returns
static const char *read_args(int argc, char **argv) {
    const char *vfile = NULL;
    int i;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            printf(MSG_LEAN_HELP, YANC_VERSION);
            exit(0);
        } else if (!strcmp(argv[i], "-V") || !strcmp(argv[i], "--version")) {
            printf("leancomp %s\n", YANC_VERSION);
            exit(0);
        } else if (!strcmp(argv[i], "--chain") && i + 1 < argc) {
            CHAIN = atof(argv[++i]);
        } else if (!strcmp(argv[i], "--async") && i + 1 < argc) {
            ASYNC_MAX = atoi(argv[++i]);
            async_given = 1;
        } else if (!strcmp(argv[i], "--no-rotate")) {
            ROTATE = 0;
        } else if (!strcmp(argv[i], "--no-narrow")) {
            NARROW = 0;
        } else if (!strcmp(argv[i], "--no-measure")) {
            MEASURE = 0;
        } else if (!strcmp(argv[i], "--size")) {
            SIZE = 1;
        } else if (!strcmp(argv[i], "--report") && i + 1 < argc) {
            REPORT = argv[++i];
        } else if (!strcmp(argv[i], "--single")) {
            single = 1;
        } else if (!strcmp(argv[i], "--sarif") && i + 1 < argc) {
            sarif = argv[++i];
        } else if (argv[i][0] == '-' || vfile) {
            fprintf(stderr, MSG_LEAN_ERR_ARG, argv[i]);
            fprintf(stderr, MSG_LEAN_HELP, YANC_VERSION);
            exit(EXIT_FAILURE);
        } else {
            vfile = argv[i];
        }
    }
    if (!vfile) {
        fprintf(stderr, MSG_LEAN_HELP, YANC_VERSION);
        exit(EXIT_FAILURE);
    }
    if (CHAIN != 0 && CHAIN < 1.0) {
        CHAIN = 1.0;
    }
    return vfile;
}

// prdir and prname, from <folder>/<name>.sv
static void name_processor(const char *vfile) {
    int n = (int)strlen(vfile);
    char *p;
    if (n < 4 || strcmp(vfile + n - 3, ".sv")) {
        fatal(MSG_LEAN_ERR_NOT_V, vfile);
    }
    prdir = zalloc((size_t)n + 2);
    strcpy(prdir, vfile);
    for (p = prdir; *p; p++) {
        if (*p == '\\') {
            *p = '/';
        }
    }
    p = strrchr(prdir, '/');
    if (p) {
        *p = 0;
        prname = p + 1;
    } else {
        prname = zalloc((size_t)n + 1);
        strcpy(prname, prdir);
        strcpy(prdir, ".");
    }
    prname[strlen(prname) - 3] = 0;
}

// what the processor's top says of it
static void read_params(const char *vfile) {
    char *t;
    long v;
    t = slurp(vfile, 1);
    if (vparam(t, "NUBITS", &v)) {
        NU = (int)v;
    }
    if (vparam(t, "NBOPER", &v)) {
        NBOPER = (int)v;
    }
    if (vparam(t, "NUGAIN", &v)) {
        NUGAIN = v;
    }
    if (vparam(t, "SDEPTH", &v)) {
        SDEPTH = (int)v;
    }
    if (vparam(t, "DDEPTH", &v)) {
        DDEPTH = (int)v;
    }
    if (vparam(t, "FFTSIZ", &v)) {
        FFTSIZ = (int)v;
    }
    if (vparam(t, "PIPELN", &v)) {
        PIPELN = (int)v;
    }
    if (vparam(t, "CKSTEP", &v)) {
        CKSTEP = (int)v;
    }
    if (vparam(t, "ITRADD", &v)) {
        ITRADD = (int)v;
    }
    if (vparam(t, "NLINK", &v)) {
        NLINK = (int)v;
    }
    TOMS = vbits(t, "TOMS");
    CADS = vbits(t, "CADS");
    LSYNC = vbits(t, "LSYNC");
    if (vparam(t, "NBMANT", &v)) {
        NBMANT = (int)v;
    }
    if (vparam(t, "NBEXPO", &v)) {
        NBEXPO = (int)v;
    }
    if (vparam(t, "FROUND", &v)) {
        FROUND = (int)v;
    }
    NIN = vport(t, "req_in");
    NOUT = vport(t, "out_en");
    {
        const char *end = strstr(t, ");"), *q;
        PIN_TMB = (q = strstr(t, "output toma_vld")) != NULL && end && q < end;
        PIN_CDB = (q = strstr(t, "cade_vld_")) != NULL && end && q < end;
    }
    free(t);
    MASK = (NU >= 64) ? ~0ull : (1ull << NU) - 1;
    if (SDEPTH < 1) {
        SDEPTH = 1;
    }
    if (DDEPTH < 1) {
        DDEPTH = 1;
    }
}

static void read_memories(void) {
    char path[4096];
    snprintf(path, sizeof path, "%s/%s_inst.mif", prdir, prname);
    imem = read_mif(path, &MINSTS);
    if (MINSTS == 0) { // asmcomp stopped before it wrote the program
        fatal(MSG_LEAN_ERR_EMPTY, path);
    }
    snprintf(path, sizeof path, "%s/%s_data.mif", prdir, prname);
    dmem = read_mif(path, &MDATAS);
}

// The Verilog of a file named <name>_<what>.sv, written by write
static void write_file(const char *what, void (*write)(void)) {
    char path[4096];
    snprintf(path, sizeof path, "%s/%s_%s.sv", prdir, prname, what);
    fo = fopen(path, "w");
    if (!fo) {
        fatal(MSG_LEAN_ERR_WRITE, path);
    }
    write();
    if (fclose(fo) != 0) {
        fatal(MSG_LEAN_ERR_WRITE, path);
    }
}

// --single: the processor itself, in one file
static void write_single(void) {
    char path[4096];
    SUF = "single";
    read_memories();
    write_file("single", emit_single);
    snprintf(path, sizeof path, "%s/%s_single_tb.sv", prdir, prname);
    emit_tb(path);
    printf(MSG_SINGLE_DONE, prname, MINSTS, MDATAS, prname);
}

// the program: its instructions, its data, and which of the data are arrays
static void read_program(void) {
    char path[4096];
    int i;
    snprintf(path, sizeof path, "%s/%s.sv", prdir, prname);
    if (ITRADD > 0) {
        fatal(MSG_LEAN_ERR_FEATURE, MSG_LEAN_WORD_ITR, path);
    }
    if (PIPELN != 0) {
        fatal(MSG_LEAN_ERR_FEATURE, MSG_LEAN_WORD_PIPELN, path);
    }

    read_memories();
    snprintf(path, sizeof path, "%s/data_map.txt", prdir);
    read_map(path);
    // --size: every memory is read through a register, the one form the small
    // memories of a recent FPGA (Agilex 5) take; without it they become registers
    if (SIZE && !async_given) {
        ASYNC_MAX = 0;
    }
    for (i = 0; i < narr; i++) {
        arrs[i].async = arrs[i].size <= ASYNC_MAX;
    }
}

static void run_blocks(void) {
    int b;
    start_run();
    for (b = 0; b < nblk; b++) {
        run_block(b);
    }
    analyse();
}

// the program as a graph, with what the analyses take out of it
static void understand(void) {
    int i;
    make_blocks();
    scan_data();
    run_blocks();
    // the arrays the program only shifts become circular buffers: the blocks
    // are run again, every access to such an array through its base
    find_rot();
    if (n_rot > 0) {
        for (i = 0; i < narr; i++) {
            if (rot_dir[i]) {
                v_written[base_var(i)] = 1;
                v_read[base_var(i)] = 1;
            }
        }
        run_blocks();
    }
    // the arguments that go straight to their parameters: the blocks are run
    // again, the caller writing them
    if (find_params() > 0) {
        run_blocks();
    }
    find_depth();
    split_vars();
    if (NARROW) {
        find_subs();
    }
    find_bits();
    if (NARROW && SIZE) {
        fuse_sums();
    }
    if (NARROW) {
        find_reads();
    }
    if (NARROW && SIZE) {
        join_vars();
    }
}

// the steps of every block, and the state of each
static void plan(void) {
    int b, i;
    n_states = 0;
    // The states share one arithmetic unit, and a synthesis tool times the path
    // from the operands of one through the operation of another to the jump of a
    // third. With #CKSTEP every path has the same clocks, so each operation of
    // the unit is given the time of the slowest.
    if (CHAIN == 0) {
        CHAIN = (CKSTEP > 1) ? 5.0 : 6.0;
    }
    if (CKSTEP > 1) {
        for (i = 0; i < nnode; i++) {
            if (nodes[i].need && ula_code(nodes[i].op, NULL, NULL) &&
                op_cost(nodes[i].op) > unit_cost) {
                unit_cost = op_cost(nodes[i].op);
            }
        }
    }
    start_schedule();
    for (b = 0; b < nblk; b++) {
        if (!blks[b].reach) {
            continue;
        }
        schedule(b);
    }
    find_absorbed();
    for (b = 0; b < nblk; b++) {
        if (blks[b].reach && !absorbed[b]) {
            blks[b].s0 = n_states;
            n_states += blks[b].nsteps;
        }
    }
    STW = clog2(n_states) ? clog2(n_states) : 1;
    burst_bits();
}

static void write_circuit(void) {
    char path[4096];
    dry = 1;
    emit(); // finds the values that cross a step
    share_temps();
    dry = 0;
    write_file("lean", emit);
    snprintf(path, sizeof path, "%s/%s_lean_tb.sv", prdir, prname);
    emit_tb(path);
}

int main(int argc, char **argv) {
    const char *vfile;

    console_utf8();
    lang_en = yanc_lang(&argc, argv, "leancomp");
    vfile = read_args(argc, argv);
    if (sarif) {
        sarif_open(sarif, vfile, "leancomp", YANC_VERSION);
    }
    name_processor(vfile);
    read_params(vfile);
    if (single) {
        write_single();
        sarif_done();
        return 0;
    }
    read_program();
    understand();
    plan();
    write_circuit();

    printf(MSG_LEAN_DONE, prname, n_states, MINSTS, n_vars, n_temps * NU, n_arr_used, n_arr_bits,
           has_mul ? MSG_LEAN_WORD_YES : MSG_LEAN_WORD_NO);
    if (n_rot > 0) {
        printf(MSG_LEAN_ROT, n_rot);
    }
    report();
    sarif_done();
    return 0;
}
