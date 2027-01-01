// ----------------------------------------------------------------------------
// the processor or the circuit: the numbers to choose by ----------------------
// ----------------------------------------------------------------------------
// The dedicated circuit is not always the better one: a short program whose
// time goes in a loop comes out smaller and faster than its processor, a long
// one faster and larger (docs/design/lean-circuit.md). So leancomp ends by
// putting the two side by side: what each is made of, how many clocks the
// circuit is likely to save, and, with Yosys on the PATH, the logic each takes,
// synthesized there and then. The verdict is a reading of those numbers.
// ----------------------------------------------------------------------------

#include "../Headers/report.h"

#include "../Headers/flow.h"
#include "../Headers/graph.h"
#include "../Headers/isa.h"
#include "../Headers/memory.h"
#include "../Headers/mux.h"
#include "../Headers/options.h"
#include "../Headers/processor.h"
#include "../Headers/rotate.h"
#include "../Headers/schedule.h"
#include "../Headers/util.h"
#include "../Headers/verilog.h"
#include "../Headers/messages.h"
#include "../../common/exe_dir.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#define getcwd _getcwd
#define NULLDEV "NUL"
#else
#include <unistd.h>
#define NULLDEV "/dev/null"
#endif

// The cells of the last statistics block of a Yosys log: the ALUTs, the
// flip-flops, the memory blocks and the multipliers of synth_intel_alm.
// Yosys 0.56 prints "<cell> <count>", 0.66 "<count> <cell>".
static int ys_cells(const char *path, long *alut, long *ff, long *ram, long *dsp) {
    char *t = slurp(path, 0), *p, *q;
    if (!t) {
        return 0;
    }
    for (p = t, q = NULL; (p = strstr(p, "Printing statistics")) != NULL; p++) {
        q = p;
    }
    *alut = *ff = *ram = *dsp = 0;
    if (!q) {
        free(t);
        return 0;
    }
    for (p = q; *p;) {
        char a[128], b[128];
        const char *cell;
        long n;
        if (sscanf(p, " %127s %127s", a, b) == 2) {
            if (a[0] >= '0' && a[0] <= '9') {
                n = atol(a);
                cell = b;
            } else {
                n = atol(b);
                cell = a;
            }
            if (!strncmp(cell, "MISTRAL_ALUT", 12)) {
                *alut += n;
            } else if (!strcmp(cell, "MISTRAL_FF")) {
                *ff += n;
            } else if (!strncmp(cell, "MISTRAL_M", 9) &&
                       (strstr(cell, "10K") || strstr(cell, "LAB"))) {
                *ram += n;
            } else if (!strncmp(cell, "MISTRAL_MUL", 11)) {
                *dsp += n;
            }
        }
        while (*p && *p != '\n') {
            p++;
        }
        if (*p) {
            p++;
        }
    }
    free(t);
    return *alut > 0 || *ff > 0;
}

// synthesizes `top` from `files` with Yosys, for Cyclone V cells; 1 and the counts when it worked.
// It runs in the processor's folder, with the names alone: on Windows Yosys does not
// open a path of its script that has an accent.
static int ys_run(const char *tag, const char *files, const char *blackbox, const char *top,
                  long *alut, long *ff, long *ram, long *dsp) {
    char ys[1100], log[1100], cmd[2400], back[4096];
    FILE *f;
    int ok;
    snprintf(ys, sizeof ys, "%s_area_%s.ys", prname, tag);
    snprintf(log, sizeof log, "%s_area_%s.log", prname, tag);
    if (!getcwd(back, sizeof back) || chdir(prdir) != 0) {
        return 0;
    }
    f = fopen(ys, "w");
    ok = f != NULL;
    if (ok) {
        fprintf(f, "read_verilog -sv %s\n", files);
        if (blackbox) {
            fprintf(f, "blackbox %s\n", blackbox);
        }
        fprintf(f, "synth_intel_alm -family cyclonev -top %s\nstat\n", top);
        fclose(f);
        remove(log);
        snprintf(cmd, sizeof cmd, "yosys -q -l \"%s\" \"%s\" > " NULLDEV " 2>&1", log, ys);
        ok = system(cmd) == 0 && ys_cells(log, alut, ff, ram, dsp);
        remove(ys);
    }
    if (ok) {
        remove(log); // a run that failed keeps its log
    }
    return chdir(back) == 0 && ok;
}

// one side's logic, null when nobody measured it
static void json_logic(FILE *f, int measured, long luts, long ffs, long blocks, long mults) {
    if (measured) {
        fprintf(f,
                "\"luts\": %ld, \"flip_flops\": %ld, \"memory_blocks\": %ld, \"multipliers\": %ld}",
                luts, ffs, blocks, mults);
    } else {
        fprintf(f, "\"luts\": null, \"flip_flops\": null, \"memory_blocks\": null, "
                   "\"multipliers\": null}");
    }
}

void report(void) {
    int *depth = zalloc(((size_t)nblk + 1) * sizeof *depth);
    const char *verdict;
    int b, u, n, e, ops = 0, waits = 0, regbits, measured = 0;
    double wi = 0, ws = 0, speed, area = 0;
    long pa = 0, pf = 0, pr = 0, pd = 0, ca = 0, cf = 0, cr = 0, cd = 0;

    // The clocks: the processor takes one an instruction, the circuit one a
    // step. Nobody knows here how many turns a loop takes, so a block counts
    // 10 times for each loop it is inside (a jump back to a block before it).
    for (u = 0; u < nblk; u++) {
        Blk *B = &blks[u];
        int t[2], k;
        t[0] = (B->term == T_FALL || B->term == T_RET) ? -1 : B->target;
        t[1] = (B->term == T_COND) ? B->next : -1;
        for (k = 0; k < 2; k++) {
            if (t[k] >= 0 && t[k] <= u) {
                for (b = t[k]; b <= u; b++) {
                    if (depth[b] < 6) {
                        depth[b]++;
                    }
                }
            }
        }
    }
    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        double w = 1;
        int k, turns = 1;
        for (k = 0; k < depth[b]; k++) {
            w *= 10;
        }
        if (rot_arr[b] >= 0) {
            turns = arrs[rot_arr[b]].size - 1; // the loop that shifted an array ran that many times
        }
        wi += w * turns * (B->last - B->first + 1);
        if (B->reach) {
            ws += w * B->nsteps;
        }
        if (!B->reach) {
            continue;
        }
        for (n = B->n0; n < B->n1; n++) {
            if (nodes[n].need && (nodes[n].k == K_OP1 || nodes[n].k == K_OP2) &&
                nodes[n].op != O_FFTREV) {
                ops++;
            }
        }
        if (depth[b] > 0) {
            for (e = B->e0; e < B->e1; e++) {
                if (effs[e].k == E_IN || effs[e].k == E_CAD || effs[e].k == E_TOM ||
                    effs[e].k >= E_BOT) {
                    waits = 1;
                }
            }
        }
    }
    speed = ws > 0 ? wi / ws : 1;
    regbits = n_vars + n_temps * NU +
              (sk_fixed  ? sk_max * NU
               : has_stk ? DDEPTH * NU
                         : 0) +
              (has_ret ? SDEPTH * STW : 0) + (has_burst ? BPW + BCW + NU : 0);

    printf(MSG_LEAN_CMP_HEAD, prname);
    printf(MSG_LEAN_CMP_PROG, MINSTS, n_states);
    printf(MSG_LEAN_CMP_DATA, MDATAS, regbits, n_arr_used, n_arr_bits);
    printf(MSG_LEAN_CMP_ARITH, ops);
    printf(MSG_LEAN_CMP_CLOCKS, CKSTEP, speed);

    // the logic, synthesized by Yosys when it is there
    if (MEASURE && system("yosys -V > " NULLDEV " 2>&1") == 0) {
        static const char *const cand[] = EXE_HDL_DIRS;
        char *dir = exe_find_dir(cand), files[8192];
        fflush(stdout);
        if (dir) {
            snprintf(
                files, sizeof files,
                "\"%s.sv\" \"%s/processor.sv\" \"%s/core.sv\" \"%s/ula.sv\" \"%s/addr_dec.sv\" "
                "\"%s/instr_dec.sv\"",
                prname, dir, dir, dir, dir, dir);
            measured = ys_run("sapho", files, "mem_instr mem_data", prname, &pa, &pf, &pr, &pd);
            if (measured) {
                char top[1100];
                snprintf(files, sizeof files, "\"%s_lean.sv\"", prname);
                snprintf(top, sizeof top, "%s_lean", prname);
                measured = ys_run("lean", files, NULL, top, &ca, &cf, &cr, &cd);
            }
            free(dir);
        }
        if (measured) {
            area = pa > 0 ? (double)ca / (double)pa : 0;
            printf(MSG_LEAN_CMP_LOGIC, pa, pf, ca, cf, area);
            printf(MSG_LEAN_CMP_BLOCKS, pr + 2, pd, cr,
                   cd); // the processor's two memories were left out of the synthesis
        } else {
            printf(MSG_LEAN_CMP_NOLOGIC_FAIL);
        }
    } else if (MEASURE) {
        printf(MSG_LEAN_CMP_NOLOGIC);
    }

    // the verdict
    if (measured) {
        if (area <= 1.1 && speed >= 1.5) {
            verdict = "worth_it";
            printf(MSG_LEAN_VERDICT_YES, speed);
        } else if (area <= 1.1) {
            verdict = "little_to_gain";
            printf(MSG_LEAN_VERDICT_SAME, area, speed);
        } else if (speed >= area) {
            verdict = "area_for_speed";
            printf(MSG_LEAN_VERDICT_TRADE, area, speed);
        } else {
            verdict = "not_worth_it";
            printf(MSG_LEAN_VERDICT_NO, area, speed);
        }
    } else {
        // no synthesis: a guess from what the circuit is made of
        if (n_states <= 32 && ops <= 24) {
            verdict = "likely_smaller";
            printf(MSG_LEAN_GUESS_YES, speed);
        } else {
            verdict = "likely_larger";
            printf(MSG_LEAN_GUESS_NO, speed);
        }
    }
    if (waits) {
        printf(MSG_LEAN_CMP_WAITS);
    }
    printf(MSG_LEAN_CMP_FOOT);
    if (REPORT) {
        FILE *f = fopen(REPORT, "wb");
        if (!f) {
            fatal(MSG_LEAN_ERR_WRITE, REPORT);
        }
        fprintf(f,
                "{\"verdict\": \"%s\", \"measured\": %s, \"speedup\": %.1f, \"waits_for_input\": "
                "%s, \"clocks_per_step\": %d,\n",
                verdict, measured ? "true" : "false", speed, waits ? "true" : "false", CKSTEP);
        fprintf(f, " \"processor\": {\"instructions\": %d, \"data_words\": %d, ", MINSTS, MDATAS);
        json_logic(f, measured, pa, pf, pr + 2, pd);
        fprintf(f,
                ",\n \"circuit\": {\"states\": %d, \"register_bits\": %d, \"memories\": %d, "
                "\"memory_bits\": %ld, \"operations\": %d, ",
                n_states, regbits, n_arr_used, (long)n_arr_bits, ops);
        json_logic(f, measured, ca, cf, cr, cd);
        fprintf(f, "}\n");
        if (fclose(f) != 0) {
            fatal(MSG_LEAN_ERR_WRITE, REPORT);
        }
    }
    free(depth);
}
