// api_build -- the work of the APIs that compile (api.c has the protocol): runs
// yanc on a source, with a deadline, and turns what it found and what it wrote
// into the output of the call.

#ifndef API_BUILD_H
#define API_BUILD_H

#include "json.h"

#define MAX_DIAGNOSTICS 200

typedef struct {
    const char *source_dir, *file, *output_dir, *language;    // language: "en" or "pt"
    const jval *include_dirs;                                  // NULL: none
    int processor;                                             // 0: stop at the assembly
    const char *clock_mhz, *cycles;                            // NULL: asmcomp's own
    long timeout_ms;
} build_request;

// why the call could not do its work: a path that is of no use
typedef struct { const char *reason, *param, *expected; jval *received, *message; } build_refusal;

// the kinds of file each API may return, as its schema lists them
#define ASSEMBLY_KINDS  "'assembly', 'variable_table', 'line_table', 'source_text'"
#define PROCESSOR_KINDS ASSEMBLY_KINDS ", 'processor', 'testbench', 'data_memory', 'instruction_memory', 'label_table', 'array_table', 'instruction_table'"

// The output: succeeded, diagnostics, files. NULL when there is none: with
// no->reason, the request is refused; without it, yanc did not end in time
// or ended in a way nothing explains. *omitted: the diagnostics left out.
jval *build(const build_request *r, build_refusal *no, long long *omitted);

#endif
