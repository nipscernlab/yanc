// ----------------------------------------------------------------------------
// the counted step (#CKSTEP n, #270, docs/design/counted-step.md) -------------
// ----------------------------------------------------------------------------
// What asmcomp (the processor) and leancomp (the dedicated circuit) share.

#include "ck_step.h"

int ck_step_ok(int n) {
    return n == 1 || (n >= 3 && n <= CK_STEP_MAX);
}

// The constraint goes inside the module, so that it goes with the file and
// nobody can leave it out: Quartus reads an SDC_STATEMENT attribute as a line
// of an .sdc. A path between registers that load once a step has n clocks, one
// that ends at the request of an input port, taken two clocks earlier, n - 2.
// The names are the instances of SAPHO/processor.sv, which leancomp keeps
// (a dedicated circuit has no minstr and no mdata of its own: they are in
// core). A tool that does not read it takes every path as one clock long: it
// reports less than the circuit does, never more.
static void held(FILE *f, const char *inst) {
    fprintf(f, "*%s|*core|* *%s|*minstr|* *%s|*mdata|* *%s|*hold|*", inst, inst, inst, inst);
}

void ck_step_sdc(FILE *f, const char *inst, int n, int req) {
    fprintf(f, "// the counted step (#CKSTEP %d): the paths inside have %d clocks\n", n, n);
    fprintf(f, "(* altera_attribute = \"");
    for (int r = 0; r <= (req ? 1 : 0); r++) {
        int clocks = r ? n - 2 : n;
        if (clocks == 1) {
            continue;
        }
        for (int hold = 0; hold < 2; hold++) {
            fprintf(
                f,
                "%s-name SDC_STATEMENT \\\"set_multicycle_path -end -%s %d -from [get_registers {",
                (r || hold) ? "; " : "", hold ? "hold" : "setup", clocks - hold);
            held(f, inst);
            fprintf(f, "}] -to [get_registers {");
            if (r) {
                fprintf(f, "*%s|*rq|*", inst);
            } else {
                held(f, inst);
                fprintf(f, " *%s|*oreg|*", inst);
            }
            fprintf(f, "}]\\\"");
        }
    }
    fprintf(f, "\" *)\n");
}
