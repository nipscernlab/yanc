// ----------------------------------------------------------------------------
// the testbench of the circuit, or of the single file -------------------------
// ----------------------------------------------------------------------------

#include "../Headers/testbench.h"

#include "../Headers/flow.h"
#include "../Headers/graph.h"
#include "../Headers/processor.h"
#include "../Headers/single.h"
#include "../Headers/util.h"
#include "../Headers/verilog.h"
#include "../Headers/messages.h"

#include <stdio.h>

// the testbench: the files of the processor's own (input_N.txt, output_N.txt)
void emit_tb(const char *path) {
    FILE *f = fopen(path, "w");
    int i, halt = -1, b;
    if (!f) {
        fatal(MSG_LEAN_ERR_WRITE, path);
    }
    // the state of a block that jumps to itself and does nothing else
    for (b = 0; b < nblk; b++) {
        if (blks[b].reach && blks[b].term == T_JMP && thread_of(blks[b].target) == b &&
            blks[b].nsteps == 1 && blks[b].e0 == blks[b].e1) {
            halt = state_of(b, 0);
        }
    }
    fprintf(f, "// %s_%s_tb.sv -- runs %s_%s on the files the processor's testbench uses:\n",
            prname, SUF, prname, SUF);
    fprintf(f, "// input_N.txt in, output_N.txt out, in the folder it runs in. +cycles=<n>\n// "
               "sets how many clocks (default 10000). Written by leancomp (#266).\n\n");
    fprintf(f,
            "`timescale 1ns/1ps\n\nmodule %s_%s_tb();\n\nreg clk = 0, rst = 1;\nalways #5 clk = "
            "~clk;\n\n",
            prname, SUF);
    fprintf(f, "reg  signed [%d:0] io_in = 0;\nwire signed [%d:0] io_out;\n", NU - 1, NU - 1);
    if (NIN > 0) {
        fprintf(f, "wire [%d:0] req_in;\n", NIN - 1);
    }
    if (NOUT > 0) {
        fprintf(f, "wire [%d:0] out_en;\n", NOUT - 1);
    }
    // the links' partners, as the instruction-set simulator has them with -d:
    // a TOM link's takes each word as soon as it sees it and writes it to
    // toma_k.txt; a CAD link's offers the next number of cade_k.txt as soon as
    // the last one was taken
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) {
            fprintf(f, "wire toma_%d;\nreg  valeu_%d = 0;\ninteger ftom_%d;\n", i, i, i);
        }
        if (BIT(CADS, i)) {
            fprintf(f,
                    "wire cade_%d;\nreg  taqui_%d = 0;\nreg signed [%d:0] cade_dado_%d = 0;\nreg "
                    "signed [%d:0] cw_%d = 0;\ninteger fcad_%d;\nreg cad_end_%d = 0;\n",
                    i, i, NU - 1, i, NU - 1, i, i, i);
        }
    }
    if (TOMS) {
        fprintf(f, "wire signed [%d:0] toma_dado;\n", NU - 1);
    }
    if (PIN_TMB) {
        fprintf(f, "wire toma_vld;\ninteger toma_lnk = 0;\n");
    }
    fprintf(f, "\n%s_%s dut (.clk(clk), .rst(rst)%s, .out_sig(io_out)%s%s", prname, SUF,
            NIN > 0 ? ", .in_sig(io_in)" : "", NIN > 0 ? ", .req_in(req_in)" : "",
            NOUT > 0 ? ", .out_en(out_en)" : "");
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) {
            fprintf(f, ", .toma_%d(toma_%d), .valeu_%d(valeu_%d)", i, i, i, i);
        }
        if (BIT(CADS, i)) {
            fprintf(f, ", .cade_%d(cade_%d), .taqui_%d(taqui_%d), .cade_dado_%d(cade_dado_%d)", i,
                    i, i, i, i, i);
        }
    }
    if (TOMS) {
        fprintf(f, ", .toma_dado(toma_dado)");
    }
    if (ITRADD > 0) {
        fprintf(f, ", .itr(1'b0)"); // --single only: the circuit refuses #PRACA
    }
    // the link bursts' bits: a word of the stream comes with toma_vld, on the
    // link whose T flipped last; the partner that offers words sends one at a time
    if (PIN_TMB) {
        fprintf(f, ", .toma_vld(toma_vld), .toma_fim()");
    }
    if (PIN_CDB) {
        for (i = 0; i < 64; i++) {
            if (BIT(CADS, i)) {
                fprintf(f, ", .cade_vld_%d(1'b0), .cade_fim_%d(1'b0)", i, i);
            }
        }
    }
    fprintf(f, ");\n\n");
    fprintf(f, "integer cycles, cyc = 0, halted = 0, r;\n");
    for (i = 0; i < NIN; i++) {
        fprintf(f, "integer fin_%d;\nreg signed [%d:0] in_%d = 0;\n", i, NU - 1, i);
    }
    for (i = 0; i < NOUT; i++) {
        fprintf(f, "integer fout_%d;\n", i);
    }
    fprintf(f,
            "\ninitial begin\n    if (!$value$plusargs(\"cycles=%%d\", cycles)) cycles = 10000;\n");
    for (i = 0; i < NIN; i++) {
        fprintf(f, "    fin_%d = $fopen(\"input_%d.txt\", \"r\");\n", i, i);
    }
    for (i = 0; i < NOUT; i++) {
        fprintf(f, "    fout_%d = $fopen(\"output_%d.txt\", \"w\");\n", i, i);
    }
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) {
            fprintf(f, "    ftom_%d = $fopen(\"toma_%d.txt\", \"w\");\n", i, i);
        }
        if (BIT(CADS, i)) {
            fprintf(f, "    fcad_%d = $fopen(\"cade_%d.txt\", \"r\");\n", i, i);
        }
    }
    // between two edges: a circuit that reads a port in its first step asks for
    // the word at the falling edge at 10, and rst changing at that same time lost it
    fprintf(f, "    #7 rst = 0;\nend\n\n");
    if (TOMS || CADS) {
        fprintf(f, "always @(posedge clk) if (!rst) begin\n");
        for (i = 0; i < 64; i++) {
            if (BIT(TOMS, i)) {
                fprintf(f,
                        "    if (toma_%d != valeu_%d) begin $fdisplay(ftom_%d, \"%%0d\", "
                        "toma_dado); valeu_%d <= toma_%d;",
                        i, i, i, i, i);
            }
            if (BIT(TOMS, i) && PIN_TMB) {
                fprintf(f, " toma_lnk <= %d;", i);
            }
            if (BIT(TOMS, i)) {
                fprintf(f, " end\n");
            }
            if (BIT(TOMS, i) && PIN_TMB) {
                fprintf(f,
                        "    if (toma_vld && toma_lnk == %d) $fdisplay(ftom_%d, \"%%0d\", "
                        "toma_dado);\n",
                        i, i);
            }
            if (BIT(CADS, i)) {
                fprintf(
                    f,
                    "    if (cade_%d == taqui_%d && fcad_%d != 0 && !cad_end_%d) begin\n        r "
                    "= $fscanf(fcad_%d, \"%%d\", cw_%d);\n        if (r == 1) begin cade_dado_%d "
                    "<= cw_%d; taqui_%d <= ~taqui_%d; end else cad_end_%d <= 1;\n    end\n",
                    i, i, i, i, i, i, i, i, i, i, i);
            }
        }
        fprintf(f, "end\n\n");
    }
    if (NIN > 0) {
        fprintf(f, "always @(*) begin\n    io_in = 0;\n");
        for (i = 0; i < NIN; i++) {
            fprintf(f, "    if (req_in[%d]) io_in = in_%d;\n", i, i);
        }
        fprintf(f, "end\n\nalways @(negedge clk) begin\n");
        for (i = 0; i < NIN; i++) {
            fprintf(f, "    if (fin_%d != 0 && req_in[%d]) r = $fscanf(fin_%d, \"%%d\", in_%d);\n",
                    i, i, i, i);
        }
        fprintf(f, "end\n\n");
    }
    fprintf(f, "always @(posedge clk) begin\n");
    for (i = 0; i < NOUT; i++) {
        fprintf(f, "    if (out_en[%d]) $fdisplay(fout_%d, \"%%0d\", io_out);\n", i, i);
    }
    fprintf(f, "    cyc <= cyc + 1;\n");
    if (halt >= 0 && CKSTEP > 1) {
        fprintf(f, "    if (dut.p_%s_lean.core.st == %d) halted <= halted + 1; else halted <= 0;\n",
                prname, halt);
    } else if (halt >= 0) {
        fprintf(f, "    if (dut.st == %d) halted <= halted + 1; else halted <= 0;\n", halt);
    }
    fprintf(
        f,
        "    if (cyc >= cycles || halted >= %d) begin\n        $display(\"lean: %%0d cycles%%s\", "
        "cyc, halted >= %d ? \", halted\" : \"\");\n        $finish;\n    end\nend\n\nendmodule\n",
        4 * CKSTEP, 4 * CKSTEP);
    if (fclose(f) != 0) {
        fatal(MSG_LEAN_ERR_WRITE, path);
    }
}
