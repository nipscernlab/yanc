// ----------------------------------------------------------------------------
// routines for generating the .v files ---------------------------------------
// ----------------------------------------------------------------------------

// global includes
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>

// local includes
#include "../Headers/t2t.h"
#include "../Headers/eval.h"
#include "../Headers/opcodes.h"
#include "../Headers/simulacao.h"
#include "../Headers/messages.h"
#include "../../common/xstr.h"
#include "../../common/ck_step.h"

// ----------------------------------------------------------------------------
// helper functions -----------------------------------------------------------
// ----------------------------------------------------------------------------

// Verilator drops internal signals that don't fan out to a port, and forbids a
// hierarchical reference into a module (e.g. the _tb.v doing proc.valr10) unless
// the target is public. Signals that are *traced* survive on their own -- the
// waveform dump keeps them -- so only the ones fenced OUT of the trace (the valr
// PC-delay chain, linetab, the raw comp halves) or referenced hierarchically
// (valr10, for the $finish) carry this attribute. To Icarus it is a comment.
#define VPUB " /* verilator public_flat */"

// whether the signal im is the imaginary half of the comp signal re: re is
// <x>_e_ and im is <x>_i_e_ (the compilers name a comp's halves x and x_i)
static int imag_of(const char *re, const char *im) {
    size_t n = strlen(re);
    if (n < 3 || strlen(im) != n + 2) {
        return 0;
    }
    return strncmp(re, im, n - 3) == 0 && strcmp(im + n - 3, "_i_e_") == 0;
}

// #CKSTEP (#270): the waveform's mirrors of what the core holds step with it
static const char *step_en(void) {
    static char en[600];
    if (ck_step == 1) {
        return "";
    }
    snprintf(en, sizeof(en), "if (p_%s.ce) ", prname);
    return en;
}

// ----------------------------------------------------------------------------
// generates the verilog file with a processor instance -----------------------
// ----------------------------------------------------------------------------

void hdl_vv_file(int n_ins, int n_dat, int nbopr, int itr_addr, int toaqui_addr) {
    // ------------------------------------------------------------------------
    // create the .v file for writing -----------------------------------------
    // ------------------------------------------------------------------------

    char tmp[2048];
    snprintf(tmp, sizeof(tmp), "%s/%s.v", proc_dir, prname);

    FILE *f_veri = fopen(tmp, "w");

    // ------------------------------------------------------------------------
    // write the module header and ports --------------------------------------
    // ------------------------------------------------------------------------

    int comma;
    int nbioin = (nuioin > 1) ? (int)ceil(log2(nuioin)) : 1;
    int nbioou = (nuioou > 1) ? (int)ceil(log2(nuioou)) : 1;

    // the prologue is fixed ....
    if (ck_step > 1) {
        snprintf(tmp, sizeof(tmp), "p_%s", prname);
        ck_step_sdc(f_veri, tmp, ck_step, opc_inn());
    }
    fprintf(f_veri, "module %s (\n\n", prname);
    fprintf(f_veri, "input  clk, rst,\n");

    // the data pins are in_sig and out_sig because in and out are reserved words
    // in VHDL: a processor has the same pins in the two languages (#275)

    // check whether the 'in_sig' input bus needs to be added
    if (nuioin > 0 && opc_inn()) {
        fprintf(f_veri, "input  signed [%d:0] in_sig ,\n", nubits - 1);
    }
    // always add the 'out_sig' output bus
    /*needs at least one output*/ fprintf(f_veri, "output signed [%d:0] out_sig", nubits - 1);
    comma = 0;

    // check whether anything else may come next, to add a trailing comma
    if ((nuioin > 0 && opc_inn()) || (nuioou > 0 && opc_out()) || (itr_addr != 0) ||
        (toaqui_addr != 0)) {
        fprintf(f_veri, ",\n");
        comma = 1;
    }

    // check whether input-port control needs to be added
    if (nuioin > 0 && opc_inn()) {
        fprintf(f_veri, "output [%d:0] req_in", nuioin - 1);
        comma = 0;
    }

    // check whether anything else may come next, to add a trailing comma
    if ((nuioou > 0 && opc_out()) || (itr_addr != 0) || (toaqui_addr != 0)) {
        if (comma == 0) {
            fprintf(f_veri, ",\n");
            comma = 1;
        }
    }

    // check whether output-port control needs to be added
    if (nuioou > 0 && opc_out()) {
        fprintf(f_veri, "output [%d:0] out_en", nuioou - 1);
        comma = 0;
    }

    // check whether anything else may come next, to add a trailing comma
    if ((itr_addr != 0) || (toaqui_addr != 0)) {
        if (comma == 0) {
            fprintf(f_veri, ",\n");
            comma = 1;
        }
    }

    // check whether the interrupt pin needs to be added
    if (itr_addr != 0) {
        fprintf(f_veri, "input  itr");
        comma = 0;
    }

    // check whether the #TOAQUI tracker pin needs to be added
    if (toaqui_addr != 0) {
        if (comma == 0) {
            fprintf(f_veri, ",\n");
            comma = 1;
        }
    }
    if (toaqui_addr != 0) {
        fprintf(f_veri, "output cheguei");
        comma = 0;
    }

    // the links to partner processors (docs/design/toma-and-cade-links.md): per link
    // k only the pins of the instructions the program uses on it; 'out' always
    // comes before, so each starts with its own comma
    for (int k = 0; k < lnk_count(); k++) {
        if (lnk_tom(k)) {
            fprintf(f_veri, ",\noutput toma_%d,\ninput  valeu_%d", k, k);
        }
        if (lnk_cad(k)) {
            fprintf(f_veri,
                    ",\noutput cade_%d,\ninput  taqui_%d,\ninput  signed [%d:0] cade_dado_%d", k, k,
                    nubits - 1, k);
        }
    }
    // the value toma() offers, one for every link (wired to each partner's
    // cade_dado_j)
    if (opc_tom()) {
        fprintf(f_veri, ",\noutput signed [%d:0] toma_dado", nubits - 1);
    }
    // the link bursts (#262): the writer's valid and last-word bits, one for
    // every link as toma_dado; the reader's, per link it reads with CDB
    if (opc_tmb()) {
        fprintf(f_veri, ",\noutput toma_vld,\noutput toma_fim");
    }
    if (opc_cdb()) {
        for (int k = 0; k < lnk_count(); k++) {
            if (lnk_cad(k)) {
                fprintf(f_veri, ",\ninput  cade_vld_%d,\ninput  cade_fim_%d", k, k);
            }
        }
    }

    // close the port list
    fprintf(f_veri, ");\n\n");

    // Fence everything that is not a <proc>-level user mirror out of the
    // Verilator waveform: the I/O connection + tap wires below, the processor
    // core, and the address decoders. Reopened with tracing_on right before the
    // mirror block, so the trace carries only the signals the _tb.v $dumpvars.
    // A no-op comment for Icarus and synthesis.
    fprintf(f_veri, "/* verilator tracing_off */\n\n");

    // ------------------------------------------------------------------------
    // I/O interface wires ----------------------------------------------------
    // ------------------------------------------------------------------------

    // no input bus: a wire is needed so it can be tied off into the processor,
    // at 0 (an undriven wire would be a don't care, docs/design/README.md)
    if (nuioin == 0 || !opc_inn()) {
        fprintf(f_veri, "wire [%d:0] in_sig = 0;\n", nubits - 1);
    }

    // no interrupt pin: a wire is needed for the processor connection
    if (itr_addr == 0) {
        fprintf(f_veri, "wire itr = 1'b0;\n");
    }

    // no #TOAQUI marker: a local wire absorbs the processor's cheguei output
    if (toaqui_addr == 0) {
        fprintf(f_veri, "wire cheguei;\n");
    }

    // the links: the processor's per-link vectors, joined to the pins of the
    // links the program uses and tied off elsewhere
    {
        int nl = (lnk_count() > 0) ? lnk_count() : 1;
        fprintf(f_veri, "wire [%d:0] lk_toma, lk_cade, lk_valeu, lk_taqui;\n", nl - 1);
        fprintf(f_veri, "wire [%d:0] lk_cade_dado;\n", nl * nubits - 1);
        fprintf(f_veri, "wire [%d:0] lk_toma_dado;\n", nubits - 1);
        for (int k = 0; k < nl; k++) {
            if (lnk_tom(k)) {
                fprintf(f_veri, "assign toma_%d = lk_toma[%d];\nassign lk_valeu[%d] = valeu_%d;\n",
                        k, k, k, k);
            } else {
                fprintf(f_veri, "assign lk_valeu[%d] = 1'b0;\n", k);
            }
            if (lnk_cad(k)) {
                fprintf(f_veri,
                        "assign cade_%d = lk_cade[%d];\nassign lk_taqui[%d] = taqui_%d;\nassign "
                        "lk_cade_dado[%d:%d] = cade_dado_%d;\n",
                        k, k, k, k, (k + 1) * nubits - 1, k * nubits, k);
            } else {
                fprintf(f_veri, "assign lk_taqui[%d] = 1'b0;\nassign lk_cade_dado[%d:%d] = 0;\n", k,
                        (k + 1) * nubits - 1, k * nubits);
            }
        }
        if (opc_tom()) {
            fprintf(f_veri, "assign toma_dado = lk_toma_dado;\n");
        }
        // the link bursts (#262)
        fprintf(f_veri, "wire lk_toma_vld, lk_toma_fim;\nwire [%d:0] lk_cade_vld, lk_cade_fim;\n",
                nl - 1);
        if (opc_tmb()) {
            fprintf(f_veri, "assign toma_vld = lk_toma_vld;\nassign toma_fim = lk_toma_fim;\n");
        }
        for (int k = 0; k < nl; k++) {
            if (opc_cdb() && lnk_cad(k)) {
                fprintf(f_veri,
                        "assign lk_cade_vld[%d] = cade_vld_%d;\nassign lk_cade_fim[%d] = "
                        "cade_fim_%d;\n",
                        k, k, k, k);
            } else {
                fprintf(f_veri, "assign lk_cade_vld[%d] = 1'b0;\nassign lk_cade_fim[%d] = 1'b0;\n",
                        k, k);
            }
        }
    }

    // always needed for the processor connection
    fprintf(f_veri, "wire proc_req_in, proc_out_en;\n");

    // always needed for the processor connection
    fprintf(f_veri, "wire [%d:0] addr_in;\n", nbioin - 1);
    fprintf(f_veri, "wire [%d:0] addr_out;\n\n", nbioou - 1);

    // ------------------------------------------------------------------------
    // simulation interface wires ---------------------------------------------
    // ------------------------------------------------------------------------

    // The simulation-visibility harness (mem/PC taps below, plus the user
    // variable / array mirrors further down) is for waveform viewing only and
    // must stay out of synthesis. It is compiled for Icarus -- which predefines
    // __ICARUS__ -- and for Verilator when the user passes +define+YANC_TRACE
    // (traced mirrors survive on their own; only fenced/hierarchical signals
    // need VPUB -- see the macro note above).
    // Verilog `ifdef has no OR, so fold both triggers into one guard macro; the
    // `ifndef keeps a multi-.v compile from warning on a second definition.
    fprintf(f_veri,
            "`ifdef __ICARUS__\n `ifndef YANC_SIM_VIS\n  `define YANC_SIM_VIS\n `endif\n`endif\n");
    fprintf(
        f_veri,
        "`ifdef YANC_TRACE\n `ifndef YANC_SIM_VIS\n  `define YANC_SIM_VIS\n `endif\n`endif\n\n");

    fprintf(f_veri, "`ifdef YANC_SIM_VIS\n");
    // access to the variables in data memory
    fprintf(f_veri, "wire mem_wr;\n");
    fprintf(f_veri, "wire [%d:0] mem_addr_wr;\n", (int)ceil(log2(n_dat) - 1));
    // the word written: the output pins carried it too until the burst out put
    // its words on them alone (#242), so the mirrors take it from here
    fprintf(f_veri, "wire [%d:0] mem_data_wr;\n", nubits - 1);
    // access to the instruction index in the program counter
    fprintf(f_veri, "wire [%d:0] pc_sim_val;\n", (int)ceil(log2(n_ins) - 1));
    fprintf(f_veri, "`endif\n\n");

    // ------------------------------------------------------------------------
    // processor parameters ---------------------------------------------------
    // ------------------------------------------------------------------------

    fprintf(f_veri, "processor#(.NUBITS(%d),\n", nubits);
    fprintf(f_veri, ".NBMANT(%d),\n", nbmant);
    fprintf(f_veri, ".NBEXPO(%d),\n", nbexpo);
    fprintf(f_veri, ".NBOPER(%d),\n", nbopr);
    fprintf(f_veri, ".NUGAIN(%d),\n",
            opc_norm() ? nugain : 1); // read only by norm(); 1 fits any width
    fprintf(f_veri, ".MDATAS(%d),\n", n_dat);
    fprintf(f_veri, ".MINSTS(%d),\n", n_ins);
    fprintf(f_veri, ".SDEPTH(%d),\n", sdepth);
    fprintf(f_veri, ".DDEPTH(%d),\n", ddepth);
    fprintf(f_veri, ".NBIOIN(%d),\n", nbioin);
    fprintf(f_veri, ".NBIOOU(%d),\n", nbioou);
    fprintf(f_veri, ".FFTSIZ(%d),\n", fftsiz);
    fprintf(f_veri, ".FROUND(%d),\n", fround);
    if (pipe_opts) {
        fprintf(
            f_veri, ".PIPELN(%d),\n",
            pipe_opts); // #237: only when asked, so a program without #PIPELN writes what it wrote
    }
    if (ck_step > 1) {
        fprintf(f_veri, ".CKSTEP(%d),\n", ck_step); // #270: as #PIPELN, only when asked
    }

    // if there's an interrupt, set its address on the processor
    if (itr_addr != 0) {
        fprintf(f_veri, ".ITRADD(%d),\n", itr_addr);
    }

    // if there's a #TOAQUI marker, set its address on the processor
    if (toaqui_addr != 0) {
        fprintf(f_veri, ".TOAQUIADDR(%d),\n", toaqui_addr);
    }

    // the links the program uses, and which are on my clock (#LKSYNC)
    if (lnk_count() > 0) {
        int n = lnk_count();
        fprintf(f_veri, ".NLINK(%d),\n", n);
        fprintf(f_veri, ".TOMS(%d'b", n);
        for (int k = n - 1; k >= 0; k--) {
            fputc(lnk_tom(k) ? '1' : '0', f_veri);
        }
        fprintf(f_veri, "),\n");
        fprintf(f_veri, ".CADS(%d'b", n);
        for (int k = n - 1; k >= 0; k--) {
            fputc(lnk_cad(k) ? '1' : '0', f_veri);
        }
        fprintf(f_veri, "),\n");
        fprintf(f_veri, ".LSYNC(%d'b", n);
        for (int k = n - 1; k >= 0; k--) {
            fputc(lnk_sync(k) ? '1' : '0', f_veri);
        }
        fprintf(f_veri, "),\n");
    }

    // ------------------------------------------------------------------------
    // dynamic resource allocation --------------------------------------------
    // ------------------------------------------------------------------------

    for (int i = 0; i < opc_cnt(); i++) {
        fprintf(f_veri, ".%s(1),\n", opc_get(i));
    }

    // how much of the optional hardware this program switches on
    printf(MSG_INFO_ISA_USAGE, opc_cnt() * 100 / opc_total());
    printf(MSG_INFO_ULA_USAGE, opc_ucnt() * 100 / opc_utotal());

    // ------------------------------------------------------------------------
    // finalize the processor instance ----------------------------------------
    // ------------------------------------------------------------------------

    // bare names: the simulation runs in the output folder, so the folder
    // can move (and its path never has to be written in an encoding)
    fprintf(f_veri, ".DFILE(\"%s_data.mif\"),\n", prname);
    fprintf(f_veri, ".IFILE(\"%s_inst.mif\"))\n\n", prname);
    fprintf(f_veri, "`ifdef YANC_SIM_VIS\n");
    fprintf(
        f_veri,
        "p_%s (clk, rst, in_sig, out_sig, addr_in, addr_out, proc_req_in, proc_out_en, itr, "
        "cheguei, lk_toma, lk_cade, lk_valeu, lk_taqui, lk_cade_dado, lk_toma_dado, lk_toma_vld, "
        "lk_toma_fim, lk_cade_vld, lk_cade_fim, mem_wr, mem_addr_wr, mem_data_wr, pc_sim_val);\n",
        prname);
    fprintf(f_veri, "`else\n");
    fprintf(f_veri,
            "p_%s (clk, rst, in_sig, out_sig, addr_in, addr_out, proc_req_in, proc_out_en, itr, "
            "cheguei, lk_toma, lk_cade, lk_valeu, lk_taqui, lk_cade_dado, lk_toma_dado, "
            "lk_toma_vld, lk_toma_fim, lk_cade_vld, lk_cade_fim);\n",
            prname);
    fprintf(f_veri, "`endif\n\n");

    // ------------------------------------------------------------------------
    // I/O address decoders ---------------------------------------------------
    // ------------------------------------------------------------------------

    // check whether an address decoder is needed for the input ports
    if (opc_inn()) {
        // single port: hook it straight to proc_req_in
        if (nuioin == 1) {
            fprintf(f_veri, "assign req_in = proc_req_in;\n");
        } else {
            fprintf(f_veri, "addr_dec #(%d) dec_in (proc_req_in, addr_in , req_in);\n", nuioin);
        }
    }

    // check whether an address decoder is needed for the output ports
    if (opc_out()) {
        // single port: hook it straight to proc_out_en
        if (nuioou == 1) {
            fprintf(f_veri, "assign out_en = proc_out_en;\n\n");
        } else {
            fprintf(f_veri, "addr_dec #(%d) dec_out(proc_out_en, addr_out, out_en);\n\n", nuioou);
        }
    }

    // reopen tracing: from here on the <proc>-level mirror signals are the
    // only thing Verilator should keep in the waveform.
    fprintf(f_veri, "/* verilator tracing_on */\n\n");

    // ------------------------------------------------------------------------
    // simulation interface start (iverilog/verilator + gtkwave) -------------
    // ------------------------------------------------------------------------

    fprintf(f_veri,
            "// ----------------------------------------------------------------------------\n");
    fprintf(f_veri,
            "// Simulation -----------------------------------------------------------------\n");
    fprintf(f_veri,
            "// ----------------------------------------------------------------------------\n\n");

    // YANC_SIM_VIS was defined up by the simulation-interface wires above.
    fprintf(f_veri, "`ifdef YANC_SIM_VIS\n\n");

    // ------------------------------------------------------------------------
    // register I/O ports for the simulation ----------------------------------
    // ------------------------------------------------------------------------

    fprintf(f_veri,
            "// I/O ------------------------------------------------------------------------\n\n");

    // register input ports for the simulation
    for (int i = 0; i < nuioin; i++) {
        if (inn_used(i)) {
            fprintf(f_veri, "reg signed [%d:0] in_sim_%d = 0;\n", nubits - 1, i);
            fprintf(f_veri, "reg req_in_sim_%d = 0;\n", i);
        }
    }
    if (opc_inn()) {
        fprintf(f_veri, "\n");
    }

    // register output ports for the simulation
    for (int i = 0; i < nuioou; i++) {
        if (out_used(i)) {
            fprintf(f_veri, "reg signed [%d:0] out_sig_%d = 0;\n", nubits - 1, i);
            fprintf(f_veri, "reg out_en_sim_%d = 0;\n", i);
        }
    }

    // decode input ports
    if (opc_inn()) {
        // in_sim_N captures-and-holds the presented input -- that is state, so
        // clock it (a conditional assign in always @(*) infers a latch that
        // Verilator rejects). req_in_sim_N is an unconditional combinational
        // mirror, so it never latches.
        if (nuioin > 0) {
            fprintf(f_veri, "\nalways @ (posedge clk) begin\n");
        }
        for (int i = 0; i < nuioin; i++) {
            if (inn_used(i)) {
                fprintf(f_veri, "   if (req_in[%d]) in_sim_%d <= in_sig;\n", i, i);
            }
        }
        if (nuioin > 0) {
            fprintf(f_veri, "end\n");
        }

        if (nuioin > 0) {
            fprintf(f_veri, "always @ (*) begin\n");
        }
        for (int i = 0; i < nuioin; i++) {
            if (inn_used(i)) {
                fprintf(f_veri, "   req_in_sim_%d = req_in[%d];\n", i, i);
            } else {
                warn(MSG_WARN_UNUSED_IN_PORT, i);
            }
        }
        if (nuioin > 0) {
            fprintf(f_veri, "end\n");
        }
    }

    // decode output ports
    if (opc_out()) {
        // out_sig_N captures-and-holds the last written output -- that is state,
        // so clock it (a conditional assign in always @(*) infers a latch that
        // Verilator rejects). out_en_sim_N is an unconditional combinational
        // mirror, so it never latches.
        if (nuioou > 0) {
            fprintf(f_veri, "\nalways @ (posedge clk) begin\n");
        }
        for (int i = 0; i < nuioou; i++) {
            if (out_used(i)) {
                fprintf(f_veri, "   if (out_en[%d]) out_sig_%d <= out_sig;\n", i, i);
            }
        }
        if (nuioou > 0) {
            fprintf(f_veri, "end\n");
        }

        if (nuioou > 0) {
            fprintf(f_veri, "always @ (*) begin\n");
        }
        for (int i = 0; i < nuioou; i++) {
            if (out_used(i)) {
                fprintf(f_veri, "   out_en_sim_%d = out_en[%d];\n", i, i);
            } else {
                warn(MSG_WARN_UNUSED_OUT_PORT, i);
            }
        }
        if (nuioou > 0) {
            fprintf(f_veri, "end\n\n");
        }
    }

    // ------------------------------------------------------------------------
    // register user variables for the simulation -----------------------------
    // ------------------------------------------------------------------------

    fprintf(f_veri,
            "// variables ------------------------------------------------------------------\n\n");

    // Emit the float decode helpers once (if any float variable or array needs
    // them), as a single block fenced out of the trace -- instead of inline-
    // fencing them on the first float encountered (which also duplicated them
    // across the variable and the array loops).
    int has_float = 0;
    for (int i = 0; i < sim_cont(); i++) {
        if (sim_type(i) == 2) {
            has_float = 1;
        }
    }
    for (int i = 0; i < sim_cont_arr(); i++) {
        if (sim_type_arr(i) == 2) {
            has_float = 1;
        }
    }
    if (has_float) {
        fprintf(f_veri, "/* verilator tracing_off */  // float decode helpers (not traced)\n");
        fprintf(f_veri,
                "reg signed [%d:0] sm_me2; always @ (*) sm_me2 = (mem_data_wr[%d]) ? "
                "-$signed({1'b0, mem_data_wr[%d:0]}) : $signed({1'b0, mem_data_wr[%d:0]});\n",
                nbmant, nbmant + nbexpo, nbmant - 1, nbmant - 1);
        fprintf(f_veri,
                "reg signed [%d:0] e_me2; always @ (*)  e_me2 = $signed(mem_data_wr[%d:%d]);\n",
                nbexpo - 1, nbmant + nbexpo - 1, nbmant);
        fprintf(f_veri, "/* verilator tracing_on */\n\n");
    }

    // create a register for each found int / float variable
    for (int i = 0; i < sim_cont(); i++) {
        // int: use the reg data type in the simulation
        if (sim_type(i) == 1) {
            fprintf(f_veri, "reg [%d:0] %s = 0;\n", nubits - 1, sim_name(i));
        }

        // float: use the real data type (sm_me2/e_me2 decode helpers above)
        if (sim_type(i) == 2) {
            fprintf(f_veri, "real %s = 0.0;\n", sim_name(i));
        }
    }

    // comp: the real/imag halves are joined into comp_<name> below and only that
    // joined signal is shown, so emit all the raw halves as one block fenced out
    // of the trace (they keep VPUB so the join wire can still read them). The init
    // is 'dx for now; ideally the binary equivalent of 0.0 -- itob(f2mf("0.0",NULL),nubits).
    {
        int has_comp_raw = 0;
        for (int i = 0; i < sim_cont(); i++) {
            if (sim_type(i) > 2) {
                has_comp_raw = 1;
            }
        }
        if (has_comp_raw) {
            fprintf(f_veri,
                    "/* verilator tracing_off */  // comp raw halves (joined below, not traced)\n");
            for (int i = 0; i < sim_cont(); i++) {
                if (sim_type(i) > 2) {
                    fprintf(f_veri, "reg [%d:0] %s" VPUB " = %d'dx;\n", nubits - 1, sim_name(i),
                            nubits);
                }
            }
            fprintf(f_veri, "/* verilator tracing_on */\n");
        }
    }

    // begin the always block that registers the variables
    fprintf(f_veri, "\nalways @ (posedge clk) %sbegin\n", step_en());
    // register each variable based on its address. A variable in a #SHARE
    // group shares its word with others, so the address would also catch
    // their writes: it follows the SETs that write IT instead, and the INCs,
    // whose write lands a cycle later (#203). While the write is registered
    // pc_sim_val is already one past the SET (measured).
    for (int i = 0; i < sim_cont(); i++) {
        fprintf(f_veri, "   if (");
        if (!sim_shared(i)) {
            fprintf(f_veri, "mem_addr_wr == %d && mem_wr", sim_addr(i));
        } else if (sim_nstore(i) == 0) {
            fprintf(f_veri, "1'b0");
        } else {
            fprintf(f_veri, "mem_wr && (");
            for (int k = 0; k < sim_nstore(i); k++) {
                fprintf(f_veri, "%spc_sim_val == %d", k ? " || " : "", sim_store_at(i, k) + 1);
            }
            fprintf(f_veri, ")");
        }
        if (sim_type(i) == 2) {
            fprintf(f_veri, ") %s <= sm_me2*$pow(2.0,e_me2);\n", sim_name(i));
        } else {
            fprintf(f_veri, ") %s <= $signed(mem_data_wr);\n", sim_name(i));
        }
    }
    fprintf(f_veri, "end\n\n");

    // for comp variables ...
    // combine real and imag parts into a variable twice the width
    int has_comp = 0;
    for (int i = 0; i < sim_cont(); i++) {
        if (sim_type(i) == 3) {
            has_comp = 1;
            for (int j = 0; j < sim_cont(); j++) {
                if (imag_of(sim_name(i), sim_name(j))) {
                    fprintf(f_veri, "wire [16+%d*2-1:0] comp_%s = {8'd%d, 8'd%d, %s, %s};\n",
                            nubits, sim_name(i), nbmant, nbexpo, sim_name(i), sim_name(j));
                }
            }
        }
    }

    if (has_comp == 1) {
        fprintf(f_veri, "\n");
    }

    // ------------------------------------------------------------------------
    // register user arrays for the simulation --------------------------------
    // ------------------------------------------------------------------------

    if (sim_cont_arr() > 0) {
        fprintf(
            f_veri,
            "// arrays ---------------------------------------------------------------------\n\n");
    }

    // create a register for each array element
    for (int i = 0; i < sim_cont_arr(); i++) {
        for (int j = 0; j < sim_size_arr(i); j++) {
            // grab the value from the .mif file
            char *val = sim_mem(sim_addr_arr(i) + j);

            // int: use the reg data type in the simulation
            if (sim_type_arr(i) == 1) {
                fprintf(f_veri, "reg [%d-1:0] %s%04d=%d'b%s;\n", nubits, sim_name_arr(i), j, nubits,
                        val);
            }

            // float: use the real data type in the simulation
            if (sim_type_arr(i) == 2) {
                fprintf(f_veri, "real %s%04d = %f;\n", sim_name_arr(i), j, mf2f(val));
            }

            // comp: use reg in the simulation
            if (sim_type_arr(i) > 2) {
                fprintf(f_veri, "reg [%d-1:0] %s%04d=%d'b%s;\n", nubits, sim_name_arr(i), j, nubits,
                        val);
            }
            free(val);
        }
    }

    // begin the always block that registers the array variables
    if (sim_cont_arr() > 0) {
        fprintf(f_veri, "\nalways @ (posedge clk) %sbegin\n", step_en());
    }
    // register each element based on its address. An #arrayo's words are
    // other arrays' too (cmmcomp's __ovl, #234), so the address would also
    // catch their writes: it also asks for one of the stores into IT, as a
    // #SHARE variable does above (pc_sim_val one past the store)
    for (int i = 0; i < sim_cont_arr(); i++) {
        char *own = xstrdup("");
        if (sim_ovl_arr(i)) {
            free(own);
            own = xstrdup(sim_nstore_arr(i) ? " && (" : " && 1'b0");
            for (int k = 0; k < sim_nstore_arr(i); k++) {
                char *o = xasprintf("%s%spc_sim_val == %d", own, k ? " || " : "",
                                    sim_store_at_arr(i, k) + 1);
                free(own);
                own = o;
            }
            if (sim_nstore_arr(i)) {
                char *o = xasprintf("%s)", own);
                free(own);
                own = o;
            }
        }
        for (int j = 0; j < sim_size_arr(i); j++) {
            if (sim_type_arr(i) == 2) {
                fprintf(f_veri,
                        "   if (mem_addr_wr == %d && mem_wr%s) %s%04d <= sm_me2*$pow(2.0,e_me2);\n",
                        sim_addr_arr(i) + j, own, sim_name_arr(i), j);
            } else {
                fprintf(f_veri,
                        "   if (mem_addr_wr == %d && mem_wr%s) %s%04d <= $signed(mem_data_wr);\n",
                        sim_addr_arr(i) + j, own, sim_name_arr(i), j);
            }
        }
        free(own);
    }
    if (sim_cont_arr() > 0) {
        fprintf(f_veri, "end\n\n");
    }

    // for comp arrays ...
    // combine real and imag parts into a variable twice the width
    for (int i = 0; i < sim_cont_arr(); i++) {
        if (sim_type_arr(i) == 3) {
            for (int j = 0; j < sim_cont_arr(); j++) {
                if (imag_of(sim_name_arr(i), sim_name_arr(j))) {
                    for (int k = 0; k < sim_size_arr(i); k++) {
                        fprintf(
                            f_veri,
                            "wire [16+%d*2-1:0] comp_%s%04d = {8'd%d, 8'd%d, %s%04d, %s%04d};\n",
                            nubits, sim_name_arr(i), k, nbmant, nbexpo, sim_name_arr(i), k,
                            sim_name_arr(j), k);
                    }
                }
            }
        }
    }

    if (sim_cont_arr() > 0) {
        fprintf(f_veri, "\n");
    }

    // ------------------------------------------------------------------------
    // interface with cmm and asm instructions --------------------------------
    // ------------------------------------------------------------------------

    fprintf(f_veri,
            "// instructions ---------------------------------------------------------------\n\n");

    // create 10 registers to delay the @fim instruction
    int nreg = 10;
    // valr2 is the only shown stage (the Assembly track) -- traced, so it needs
    // no VPUB. valr1 + valr3..valr10 are PC-delay stages, emitted as one block
    // fenced out of the trace; they keep VPUB because they are not traced and
    // valr10 is read hierarchically by _tb.v for the $finish.
    fprintf(f_veri, "reg [%d:0] valr2=0;\n", nubits - 1);
    fprintf(f_veri, "/* verilator tracing_off */\n");
    for (int i = 0; i < nreg; i++) {
        int n = i + 1;
        if (n == 2) {
            continue;
        }
        fprintf(f_veri, "reg [%d:0] valr%d" VPUB "=0;\n", nubits - 1, n);
    }
    fprintf(f_veri, "/* verilator tracing_on */\n\n");

    int num_ins = get_n_ins(); // 0: an .asm written by hand, no source lines

    if (num_ins > 0) {
        // create the memory that will hold the instruction table
        fprintf(f_veri, "reg [19:0] min [0:%d-1];\n\n", num_ins);
    }
    // create the interface to that memory
    fprintf(f_veri, "/* verilator tracing_off */ reg signed [19:0] linetab" VPUB
                    " =-1; /* verilator tracing_on */\n");
    fprintf(f_veri, "reg signed [19:0] linetabs=-1;\n\n");
    // initialize the memory from the .txt file
    if (num_ins > 0) {
        fprintf(f_veri, "initial	$readmemb(\"pc_%s_mem.txt\",min);\n\n", prname);
    }
    // run the registers
    fprintf(f_veri, "always @ (posedge clk) %sbegin\n", step_en());
    if (num_ins > 0) {
        fprintf(f_veri, "if (pc_sim_val < %d) linetab <= min[pc_sim_val];\n", num_ins);
    }
    fprintf(f_veri, "linetabs <= linetab;   \n");
    // pc_sim_val is the narrow PC; valr1..valr10 are nubits-wide. Zero-extend it
    // explicitly so the assign is not a width mismatch (WIDTHEXPAND) on Verilator.
    {
        int pc_w = (int)ceil(log2(n_ins) - 1) + 1; // matches the pc_sim_val decl
        if (nubits > pc_w) {
            fprintf(f_veri, "valr1    <= {{(%d){1'b0}}, pc_sim_val};\n", nubits - pc_w);
        } else {
            fprintf(f_veri, "valr1    <= pc_sim_val;\n");
        }
    }
    // delay stages for @fim
    fprintf(f_veri, "valr2    <= valr1;\n");
    fprintf(f_veri, "valr3    <= valr2;\n");
    fprintf(f_veri, "valr4    <= valr3;\n");
    fprintf(f_veri, "valr5    <= valr4;\n");
    fprintf(f_veri, "valr6    <= valr5;\n");
    fprintf(f_veri, "valr7    <= valr6;\n");
    fprintf(f_veri, "valr8    <= valr7;\n");
    fprintf(f_veri, "valr9    <= valr8;\n");
    fprintf(f_veri, "valr10   <= valr9;\n");

    fprintf(f_veri, "end\n\n");

    // No $finish in the synthesizable proc .v -- it would be a sim-only
    // construct sneaking into hardware. The matching $finish at @fim now
    // lives in the auto-generated _tb.v (hdl_tb_file below); multi-proc
    // workflows that ship their own top-level testbench bypass the auto
    // _tb.v and drive termination themselves.

    // ------------------------------------------------------------------------
    // finalize the file ------------------------------------------------------
    // ------------------------------------------------------------------------

    fprintf(f_veri, "`endif\n\n"); // YANC_SIM_VIS
    fprintf(f_veri, "endmodule\n");

    fclose(f_veri);
}

// ----------------------------------------------------------------------------
// generates the verilog file with the processor's test-bench -----------------
// ----------------------------------------------------------------------------

void hdl_tb_file(int itr_addr, int toaqui_addr) {
    // ------------------------------------------------------------------------
    // create the .v file -----------------------------------------------------
    // ------------------------------------------------------------------------

    char tmp[2048];
    snprintf(tmp, sizeof(tmp), "%s/%s_tb.v", temp_dir, prname);

    FILE *f_veri = fopen(tmp, "w");

    // ------------------------------------------------------------------------
    // header -----------------------------------------------------------------
    // ------------------------------------------------------------------------

    fprintf(f_veri, "`timescale 1ns/1ps\n\n");

    // No YANC_SIM_VIS guard needed here: the tb only references it through the
    // hierarchical proc.<signal> dumps below, and those signals are gated inside
    // <proc>.v by <proc>.v's own guard (driven by __ICARUS__ / +define+YANC_TRACE).
    fprintf(f_veri, "module %s_tb();\n\n", prname);

    // ------------------------------------------------------------------------
    // clock and reset generation ---------------------------------------------
    // ------------------------------------------------------------------------

    fprintf(f_veri,
            "// clock and reset generation -------------------------------------------------\n\n");

    double T = 1000.0 / sim_clk(); // clock period in ns (clk frq in MHz)

    // clock and reset variables
    fprintf(f_veri, "reg clk, rst;\n\n");

    // initial block start
    fprintf(f_veri, "initial begin\n");
    // initialize clock and assert reset
    fprintf(f_veri, "    clk = 0;\n");
    fprintf(f_veri, "    rst = 1;\n");
    fprintf(f_veri, "    #%f;\n", T);
    fprintf(f_veri, "    rst = 0;\n");
    // initial block end
    fprintf(f_veri, "end\n\n");

    // clock generation -------------------------------------------------------
    fprintf(f_veri, "always #%f clk = ~clk;\n\n", T / 2.0);

    // ------------------------------------------------------------------------
    // processor interface ports ----------------------------------------------
    // ------------------------------------------------------------------------

    fprintf(f_veri,
            "// processor instance ---------------------------------------------------------\n\n");

    // The tb connection wires + I/O-port plumbing + progress counters are not in
    // the $dumpvars list, so fence the whole tb out of the Verilator trace from
    // here on; it is reopened only around the proc instance below (so the proc's
    // mirror signals still trace). clk/rst, declared above, stay traced.
    fprintf(f_veri, "/* verilator tracing_off */\n\n");

    // check whether the 'in_sig' input bus needs to be added
    if (nuioin > 0 && opc_inn()) {
        fprintf(f_veri, "reg  signed [%d:0] proc_io_in = 0;\n", nubits - 1);
    }
    // always add the 'out_sig' output bus
    /*needs at least one output*/ fprintf(f_veri, "wire signed [%d:0] proc_io_out;\n", nubits - 1);
    // check whether input-port control needs to be added
    if (nuioin > 0 && opc_inn()) {
        fprintf(f_veri, "wire [%d:0] proc_req_in;\n", nuioin - 1);
    }
    // check whether output-port control needs to be added
    if (nuioou > 0 && opc_out()) {
        fprintf(f_veri, "wire [%d:0] proc_out_en;\n\n", nuioou - 1);
    }
    // declare the cheguei wire when the wrapper exposes it
    if (toaqui_addr != 0) {
        fprintf(f_veri, "wire proc_cheguei;\n\n");
    }
    // the links (docs/design/toma-and-cade-links.md): alone, the processor gets this
    // testbench as the partner of every link -- cade(k) takes the words of
    // cade_k.txt, toma(k, x) writes into toma_k.txt (partner blocks below)
    for (int k = 0; k < lnk_count(); k++) {
        if (lnk_tom(k)) {
            fprintf(f_veri, "wire proc_toma_%d;\nreg  tb_valeu_%d = 0;\n", k, k);
        }
        if (lnk_cad(k)) {
            fprintf(f_veri,
                    "wire proc_cade_%d;\nreg  tb_taqui_%d = 0;\nreg  signed [%d:0] tb_cade_dado_%d "
                    "= 0;\n",
                    k, k, nubits - 1, k);
        }
    }
    if (opc_tom()) {
        fprintf(f_veri, "wire signed [%d:0] proc_toma_dado;\n", nubits - 1);
    }
    if (opc_tmb()) {
        fprintf(f_veri, "wire proc_toma_vld, proc_toma_fim;\n");
    }
    if (opc_tmb()) {
        fprintf(f_veri, "integer tb_toma_lnk = 0; // the link whose T flipped last (#262)\n");
    }

    // ------------------------------------------------------------------------
    // processor instance -----------------------------------------------------
    // ------------------------------------------------------------------------

    // reopen tracing just around the instance so the proc's mirror signals trace
    fprintf(f_veri, "/* verilator tracing_on */\n");

    // the prologue is fixed
    fprintf(f_veri, "%s proc(clk,rst", prname);
    // check whether the 'in_sig' input bus needs to be added
    if (nuioin > 0 && opc_inn()) {
        fprintf(f_veri, ",proc_io_in");
    }
    // always add the 'out_sig' output bus
    /*needs at least one output*/ fprintf(f_veri, ",proc_io_out");
    // check whether input-port control needs to be added
    if (nuioin > 0 && opc_inn()) {
        fprintf(f_veri, ",proc_req_in");
    }
    // check whether output-port control needs to be added
    if (nuioou > 0 && opc_out()) {
        fprintf(f_veri, ",proc_out_en");
    }
    // check whether the interrupt pin needs to be added
    if (itr_addr != 0) {
        fprintf(f_veri, ",1'b0");
    }
    // check whether the cheguei output is exposed
    if (toaqui_addr != 0) {
        fprintf(f_veri, ",proc_cheguei");
    }
    // the links, per link k: toma_k, valeu_k / cade_k, taqui_k, cade_dado_k,
    // then toma_dado (same order as the ports)
    for (int k = 0; k < lnk_count(); k++) {
        if (lnk_tom(k)) {
            fprintf(f_veri, ",proc_toma_%d,tb_valeu_%d", k, k);
        }
        if (lnk_cad(k)) {
            fprintf(f_veri, ",proc_cade_%d,tb_taqui_%d,tb_cade_dado_%d", k, k, k);
        }
    }
    if (opc_tom()) {
        fprintf(f_veri, ",proc_toma_dado");
    }
    // the link bursts (#262): the testbench takes and offers a word per
    // handshake, so it never raises valid or the last-word bit
    if (opc_tmb()) {
        fprintf(f_veri, ",proc_toma_vld,proc_toma_fim");
    }
    if (opc_cdb()) {
        for (int k = 0; k < lnk_count(); k++) {
            if (lnk_cad(k)) {
                fprintf(f_veri, ",1'b0,1'b0");
            }
        }
    }
    // close the instance
    fprintf(f_veri, ");\n\n");

    // everything past the instance (I/O-port plumbing, progress counters, the
    // $dumpvars/$finish blocks) is tb-internal -- keep it out of the trace.
    fprintf(f_veri, "/* verilator tracing_off */\n\n");

    // ------------------------------------------------------------------------
    // input-port interface ---------------------------------------------------
    // ------------------------------------------------------------------------

    if (opc_inn()) {
        fprintf(
            f_veri,
            "// input ports ----------------------------------------------------------------\n\n");
    }

    // register input ports for the simulation
    for (int i = 0; i < nuioin; i++) {
        if (inn_used(i)) {
            fprintf(f_veri, "// port %d variables\n", i);
            fprintf(f_veri, "integer data_in_%d;\n", i);
            fprintf(f_veri, "reg signed [%d:0] in_%d = 0;\n", nubits - 1, i);
            fprintf(f_veri, "reg req_in_%d = 0;\n\n", i);
        }
    }

    // open the read files for the input ports
    if (opc_inn()) {
        fprintf(f_veri, "// open a file for reading on each port\n");
        fprintf(f_veri, "initial begin\n");
    }
    for (int i = 0; i < nuioin; i++) {
        if (inn_used(i)) {
            fprintf(f_veri,
                    "    data_in_%d = $fopen(\"%s/input_%d.txt\", \"r\"); // place your input data "
                    "in this file, beside the source\n",
                    i, src_rel(), i);
        }
    }
    if (opc_inn()) {
        fprintf(f_veri, "end\n\n");
    }

    // decode input ports
    if (opc_inn()) {
        fprintf(f_veri, "// decode input ports\n");
        fprintf(f_veri, "always @ (*) begin\n");
        // Default assignment so proc_io_in is driven on every path -- a bare
        // `if (proc_req_in[N]) proc_io_in = in_N;` with no else infers a latch
        // under Verilator. The proc only samples `in` while req_in is asserted,
        // so the otherwise-0 value is never read: behaviour is unchanged.
        fprintf(f_veri, "    proc_io_in = 0;\n");
    }
    for (int i = 0; i < nuioin; i++) {
        if (inn_used(i)) {
            fprintf(f_veri, "    // port %d decoding\n", i);
            // the port's own bit of the one-hot req_in: `== 2^i` was an int
            // and went negative at port 31 (2026-10-19, cmm_ioports)
            fprintf(f_veri, "    if (proc_req_in[%d]) proc_io_in = in_%d;\n", i, i);
            fprintf(f_veri, "    req_in_%d = proc_req_in[%d];\n", i, i);
        }
    }
    if (opc_inn()) {
        fprintf(f_veri, "end\n\n");
    }

    // implement reading of the input data
    if (opc_inn()) {
        fprintf(f_veri, "// implement reading of the input data\n");
        fprintf(f_veri, "integer scan_result;\n");
        fprintf(f_veri, "always @ (negedge clk) begin  \n");
    }
    for (int i = 0; i < nuioin; i++) {
        if (inn_used(i)) {
            fprintf(f_veri, "    // reading port %d\n", i);
            fprintf(f_veri,
                    "    if (data_in_%d != 0 && proc_req_in[%d]) scan_result = $fscanf(data_in_%d, "
                    "\"%%d\", in_%d);\n",
                    i, i, i, i);
        }
    }
    if (opc_inn()) {
        fprintf(f_veri, "end\n\n");
    }

    // ------------------------------------------------------------------------
    // output-port interface --------------------------------------------------
    // ------------------------------------------------------------------------

    if (opc_out()) {
        fprintf(
            f_veri,
            "// output ports ---------------------------------------------------------------\n\n");
    }

    // register output ports
    for (int i = 0; i < nuioou; i++) {
        if (out_used(i)) {
            fprintf(f_veri, "// port %d variables\n", i);
            fprintf(f_veri, "integer data_out_%d;\n", i);
            fprintf(f_veri, "reg signed [%d:0] out_sig_%d = 0;\n", nubits - 1, i);
            fprintf(f_veri, "reg out_en_%d = 0;\n\n", i);
        }
    }

    // open the write files for the output ports
    if (opc_out()) {
        fprintf(f_veri, "// open a file for writing on each port\n");
        fprintf(f_veri, "initial begin\n");
    }
    for (int i = 0; i < nuioou; i++) {
        if (out_used(i)) {
            fprintf(f_veri,
                    "    data_out_%d = $fopen(\"output_%d.txt\", \"w\"); // check the output data "
                    "in this file\n",
                    i, i);
        }
    }
    if (opc_out()) {
        fprintf(f_veri, "end\n\n");
    }

    // decode output ports
    //
    // Combinational with UNCONDITIONAL assignment to out_sig_N: the file-write
    // block below gates on out_en_N at posedge clk and reads out_sig_N at the
    // same instant, so what matters is that out_sig_N == proc_io_out exactly
    // when out_en_N is high. The original form `if (proc_out_en[N]) out_sig_N <= proc_io_out;`
    // inferred a latch (no else) and used `<=` in combinational (COMBDLY).
    // Both Verilator warnings go away with the unconditional `=` form, and
    // the file output is unchanged because the gate is the same.
    if (opc_out()) {
        fprintf(f_veri, "// decode output ports\n");
        fprintf(f_veri, "always @ (*) begin\n");
    }
    for (int i = 0; i < nuioou; i++) {
        if (out_used(i)) {
            fprintf(f_veri, "    // port %d decoding\n", i);
            fprintf(f_veri, "    out_sig_%d = proc_io_out;\n", i);
            fprintf(f_veri, "    out_en_%d  = proc_out_en[%d];\n", i, i);
        }
    }
    if (opc_out()) {
        fprintf(f_veri, "end\n\n");
    }

    // implement writing to the file
    if (opc_out()) {
        fprintf(f_veri, "// implement writing to the file\n");
        fprintf(f_veri, "always @ (posedge clk) begin\n");
    }
    for (int i = 0; i < nuioou; i++) {
        if (out_used(i)) {
            fprintf(f_veri, "    // write to port %d\n", i);
            // An output word is NUBITS raw bits and the port has no type, so it is
            // written as SIGNED decimal: a program printing an unsigned at or above
            // 2^31 shows the negative carrying the same bits (3000000000 comes out
            // as -1294967296). Both simulators follow this -- the Verilator harness
            // writes "%d" too -- so goldens agree; to compare against a host run,
            // print the host value with %d as well, or read both back as 32-bit
            // patterns (TODO.md item 11(b)).
            // flush immediately so a produced value survives even if the sim is
            // interrupted before $finish (heavy/long sims under I/O pressure)
            fprintf(f_veri,
                    "    if (out_en_%d == 1'b1) begin $fdisplay(data_out_%d, \"%%0d\", "
                    "out_sig_%d); $fflush(data_out_%d); end\n",
                    i, i, i, i);
        }
    }
    if (opc_out()) {
        fprintf(f_veri, "end\n\n");
    }

    // ------------------------------------------------------------------------
    // the link's partner -----------------------------------------------------
    // ------------------------------------------------------------------------
    // Alone, the processor talks to this testbench on every link it uses,
    // keeping the protocol of docs/design/toma-and-cade.md: a value waits while
    // T != C. For cade(k) the testbench owns T (tb_taqui_k): with nothing
    // pending (T == the processor's C) it offers the next word of cade_k.txt
    // and flips T; when the file ends, CAD k waits forever, as it would with a
    // silent partner. For toma(k, x) it owns C (tb_valeu_k): when the
    // processor's T differs, the value is on toma_dado (held while TOM loops):
    // written to toma_k.txt, C flipped.

    for (int k = 0; k < lnk_count(); k++) {
        if (lnk_cad(k)) {
            fprintf(f_veri, "// cade(%d) partner: the words of cade_%d.txt, one per cade(%d)\n", k,
                    k, k);
            fprintf(f_veri, "integer data_cade_%d, cade_scan_%d;\nreg signed [%d:0] cade_val_%d;\n",
                    k, k, nubits - 1, k);
            fprintf(f_veri, "reg     cade_fim_%d = 0;\n", k);
            fprintf(f_veri,
                    "initial data_cade_%d = $fopen(\"%s/cade_%d.txt\", \"r\"); // the words "
                    "cade(%d) takes, beside the source\n",
                    k, src_rel(), k, k);
            fprintf(
                f_veri,
                "always @ (posedge clk) if (!cade_fim_%d && tb_taqui_%d == proc_cade_%d) begin\n",
                k, k, k);
            fprintf(f_veri,
                    "    cade_scan_%d = (data_cade_%d != 0) ? $fscanf(data_cade_%d, \"%%d\", "
                    "cade_val_%d) : 0;\n",
                    k, k, k, k);
            fprintf(f_veri,
                    "    if (cade_scan_%d == 1) begin tb_cade_dado_%d <= cade_val_%d; tb_taqui_%d "
                    "<= ~tb_taqui_%d; end\n",
                    k, k, k, k, k);
            fprintf(f_veri,
                    "    else begin cade_fim_%d <= 1'b1; $display(\"cade_%d.txt: no more words -- "
                    "the next cade(%d) waits forever\"); end\n",
                    k, k, k);
            fprintf(f_veri, "end\n\n");
        }
        if (lnk_tom(k)) {
            fprintf(f_veri, "// toma(%d, x) partner: each value goes to toma_%d.txt\n", k, k);
            fprintf(f_veri, "integer data_toma_%d;\n", k);
            fprintf(f_veri,
                    "initial data_toma_%d = $fopen(\"toma_%d.txt\", \"w\"); // the values toma(%d, "
                    "x) hands over\n",
                    k, k, k);
            fprintf(f_veri, "always @ (posedge clk) if (proc_toma_%d != tb_valeu_%d) begin\n", k,
                    k);
            fprintf(
                f_veri,
                "    $fdisplay(data_toma_%d, \"%%0d\", proc_toma_dado); $fflush(data_toma_%d);\n",
                k, k);
            fprintf(f_veri, "    tb_valeu_%d <= proc_toma_%d;\n", k, k);
            if (opc_tmb()) {
                fprintf(f_veri, "    tb_toma_lnk <= %d;\n", k);
            }
            fprintf(f_veri, "end\n\n");
        }
    }

    // TMB on a _sync link (#262): after its first word, the rest of the block
    // comes a word a clock with toma_vld, on the link whose T flipped last
    if (opc_tmb()) {
        for (int k = 0; k < lnk_count(); k++) {
            if (lnk_tom(k) && lnk_sync(k)) {
                fprintf(f_veri,
                        "always @ (posedge clk) if (proc_toma_vld && tb_toma_lnk == %d) begin "
                        "$fdisplay(data_toma_%d, \"%%0d\", proc_toma_dado); $fflush(data_toma_%d); "
                        "end\n",
                        k, k, k);
            }
        }
        fprintf(f_veri, "\n");
    }

    // ------------------------------------------------------------------------
    // signal registration, progress bar, and finish --------------------------
    // ------------------------------------------------------------------------
    // valr10 is the pipelined PC inside the <prname> module. The early-$finish
    // handler is necessary because the progress block uses wall-clock #delays
    // instead of monitoring the PC, so without this the sim would run the full
    // cycle budget even after the program has terminated.
    // This is the AUTO-generated testbench, bypassed by multi-proc workflows
    // that ship their own top-level testbench (e.g. DTW), so the unconditional
    // $finish here is fine -- those projects ignore this _tb.v entirely.

    fprintf(f_veri,
            "// signal registration, progress bar and finish ------------------------------\n\n");

    fprintf(f_veri, "integer chrys;\n\n");

    fprintf(f_veri, "always @ (posedge clk) if (proc.valr10 == %d) begin\n", sim_get_fim());
    fprintf(f_veri, "    $display(\"Info: end of program!\");\n");
    fprintf(f_veri, "    $finish;\n");
    fprintf(f_veri, "end\n\n");

    fprintf(f_veri, "initial begin\n\n");
    // the waveform, FST (#217). The name does not choose the format: Icarus
    // writes FST with vvp -fst (or IVERILOG_DUMPER=fst), Verilator with
    // --trace-fst; without them the file holds a text VCD
    fprintf(f_veri, "    $dumpfile(\"%s_tb.fst\");\n\n", prname);
    // fprintf(f_veri, "    $dumpvars(0,%s_tb);\n\n"    , prname);
    fprintf(f_veri, "    $dumpvars(0,%s_tb.clk);\n", prname);
    fprintf(f_veri, "    $dumpvars(0,%s_tb.rst);\n", prname);

    // register input ports for the simulation --------------------------------

    for (int i = 0; i < nuioin; i++) {
        if (inn_used(i)) {
            fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.req_in_sim_%d);\n", prname, i);
            fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.in_sim_%d);\n", prname, i);
        }
    }

    // register output ports for the simulation -------------------------------

    for (int i = 0; i < nuioou; i++) {
        if (out_used(i)) {
            fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.out_en_sim_%d);\n", prname, i);
            fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.out_sig_%d);\n", prname, i);
        }
    }

    // register C+- and Assembly instructions ---------------------------------

    fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.valr2);\n", prname);
    fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.linetabs);\n", prname);

    // register user variables ------------------------------------------------

    for (int i = 0; i < sim_cont(); i++) {
        if (sim_type(i) == 3) {
            // need the name of the variable that is the real part of the complex
            // and combine it with "comp_" to get the correct name
            // so first check it's not the imaginary part (doesn't end with "_i_e_")
            if (strcmp(sim_name(i) + strlen(sim_name(i)) - 5, "_i_e_") != 0) {
                fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.comp_%s);\n", prname, sim_name(i));
            }
        } else {
            fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.%s);\n", prname, sim_name(i));
        }
    }

    // register user arrays ---------------------------------------------------

    for (int i = 0; i < sim_cont_arr(); i++) {
        // if it's complex, take only the variable that is the real part
        // to compose the final name with "comp_"
        if (sim_type_arr(i) == 3) {
            // first check it's not the imaginary part (doesn't end with "_i_e_")
            if (strcmp(sim_name_arr(i) + strlen(sim_name_arr(i)) - 5, "_i_e_") != 0) {
                for (int j = 0; j < sim_size_arr(i); j++) {
                    fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.comp_%s%04d);\n", prname,
                            sim_name_arr(i), j);
                }
            }
        } else {
            for (int j = 0; j < sim_size_arr(i); j++) {
                fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.%s%04d);\n", prname, sim_name_arr(i),
                        j);
            }
        }
    }

    // The stack-pointer flags and ULA rounding-error signals below live in the
    // hand-written core/ula, gated by YANC_SIM_VIS exactly like every mirror
    // dumped above -- so they exist whenever this tb compiles at all (Icarus
    // predefines __ICARUS__; the Verilator wave flow passes +define+YANC_TRACE).
    // No `ifdef is needed here: the ungated dumps above already require
    // YANC_SIM_VIS, so the tb never reaches this point without it.
    //
    // NOTE on Verilator: these are deep inside the processor, below the
    // /* verilator tracing_off */ fence in <proc>.v, so Verilator silently drops
    // them from the trace -- the $dumpvars below are a no-op there. That is
    // intentional: Verilator is chosen for SPEED, and keeping these monitoring
    // taps alive would force it to evaluate the costly real-valued ULA
    // rounding-error logic every cycle. So under Verilator the stack/ULA monitor
    // signals are NOT in the waveform; they remain available under Icarus, where the
    // CPU subtree is fully traced and speed is not the goal.

    // if there's a CAL, register the subroutine-stack flags ------------------

    if (opc_cal()) {
        fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.p_%s.core.instr_fetch.isp_blk.isp.pointeri);\n",
                prname, prname);
        fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.p_%s.core.instr_fetch.isp_blk.isp.fl_max);\n",
                prname, prname);
        fprintf(f_veri,
                "    $dumpvars(0,%s_tb.proc.p_%s.core.instr_fetch.isp_blk.isp.fl_overflow);\n",
                prname, prname);
        fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.p_%s.core.instr_fetch.isp_blk.isp.fl_top);\n",
                prname, prname);
    }

    // register data-stack flags ----------------------------------------------

    fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.p_%s.core.sp.pointeri);\n", prname, prname);
    fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.p_%s.core.sp.fl_max);\n", prname, prname);
    fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.p_%s.core.sp.fl_overflow);\n", prname, prname);
    fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.p_%s.core.sp.fl_top);\n", prname, prname);

    // register rounding-error flags ------------------------------------------

    fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.p_%s.core.ula.delta_float);\n", prname, prname);
    fprintf(f_veri, "    $dumpvars(0,%s_tb.proc.p_%s.core.ula.delta_int);\n\n", prname, prname);

    // +HEADER_ONLY: dump just the waveform's header (the signal list, for gen_gtkw's
    // .gtkw formatter) and bail -- one tick + $dumpflush so the $var lines are
    // emitted ($dumpvars at t=0 only registers scopes). A no-op without the
    // plusarg, so normal/regression runs are unaffected.
    fprintf(f_veri,
            "    if ($test$plusargs(\"HEADER_ONLY\")) begin #1; $dumpflush; $finish; end\n\n");

    // progress bar -----------------------------------------------------------
    //
    // Print the progress to the terminal instead of a progress.txt file. The
    // in-loop $fflush forces each line out live: when the simulator's stdout is
    // a pipe (not a TTY) it is block-buffered, so without the flush the lines
    // would only appear in lumps. The final "Simulation Complete!" needs no
    // flush -- the $finish does a normal process exit, which flushes stdout.

    fprintf(f_veri, "    for (chrys = 10; chrys <= 100; chrys = chrys + 10) begin\n");
    fprintf(f_veri, "        #%f;  // wall-clock slice of the total sim time\n",
            T * sim_clk_num() / 10);
    fprintf(f_veri, "        $display(\"Progress: %%0d%%%% complete\", chrys);\n");
    fprintf(f_veri, "        $fflush;\n");
    fprintf(f_veri, "    end\n\n");

    // end the simulation -----------------------------------------------------

    fprintf(f_veri, "    $display(\"Simulation Complete!\");\n");
    fprintf(f_veri, "    $finish;\n\n");
    fprintf(f_veri, "end\n\n"); // end of initial

    // ------------------------------------------------------------------------
    // finalize the file ------------------------------------------------------
    // ------------------------------------------------------------------------

    fprintf(f_veri, "endmodule\n");

    fclose(f_veri);
}
