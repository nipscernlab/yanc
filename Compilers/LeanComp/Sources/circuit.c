// ----------------------------------------------------------------------------
// the dedicated circuit, <name>_lean.sv ----------------------------------------
// ----------------------------------------------------------------------------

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
#include "../Headers/schedule.h"
#include "../Headers/single.h"
#include "../Headers/util.h"
#include "../Headers/variables.h"
#include "../Headers/verilog.h"
#include "../../yanc_version.h"
#include "../../common/ck_step.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// the enable a clocked block takes with #CKSTEP (#270)
static const char *ce_if(void) {
    return CKSTEP > 1 ? "if (ce) " : "";
}

// the pins of the circuit, those of the processor's top
static void emit_ports(void) {
    int i;
    P("input  clk, rst,\n");
    if (NIN > 0) {
        P("input  signed [%d:0] in_sig ,\n", NU - 1);
    }
    P("output signed [%d:0] out_sig", NU - 1);
    if (NIN > 0) {
        P(",\noutput [%d:0] req_in", NIN - 1);
    }
    if (NOUT > 0) {
        P(",\noutput [%d:0] out_en", NOUT - 1);
    }
    // the links, with the pins of the processor's top (hdl.c)
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) {
            P(",\noutput toma_%d,\ninput  valeu_%d", i, i);
        }
        if (BIT(CADS, i)) {
            P(",\noutput cade_%d,\ninput  taqui_%d,\ninput  signed [%d:0] cade_dado_%d", i, i,
              NU - 1, i);
        }
    }
    if (TOMS) {
        P(",\noutput signed [%d:0] toma_dado", NU - 1);
    }
    if (PIN_TMB) {
        P(",\noutput toma_vld,\noutput toma_fim");
    }
    if (PIN_CDB) {
        for (i = 0; i < 64; i++) {
            if (BIT(CADS, i)) {
                P(",\ninput  cade_vld_%d,\ninput  cade_fim_%d", i, i);
            }
        }
    }
    P(");\n\n");
}

// The counted step (#CKSTEP, #270, docs/design/counted-step.md): the circuit on
// a clock faster than its logic. It steps once every CKSTEP clocks, as the
// processor does, between the modules the processor has at its pins
// (SAPHO/processor.sv, copied after the circuit). The top holds the timing
// constraint and one instance, p_<name>, which names the paths for it.
static void emit_step_top(void) {
    char inst[1100];
    int nl = NLINK > 0 ? NLINK : 1, i, io = NIN > 0 ? NIN : 1, oo = NOUT > 0 ? NOUT : 1;
    snprintf(inst, sizeof inst, "p_%s_lean", prname);
    ck_step_sdc(fo, inst, CKSTEP, NIN > 0);
    P("module %s_lean (\n\n", prname);
    emit_ports();
    P("%s_lean_step %s (.clk(clk), .rst(rst)", prname, inst);
    if (NIN > 0) {
        P(", .in_sig(in_sig), .req_in(req_in)");
    }
    P(", .out_sig(out_sig)");
    if (NOUT > 0) {
        P(", .out_en(out_en)");
    }
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) {
            P(",\n    .toma_%d(toma_%d), .valeu_%d(valeu_%d)", i, i, i, i);
        }
        if (BIT(CADS, i)) {
            P(",\n    .cade_%d(cade_%d), .taqui_%d(taqui_%d), .cade_dado_%d(cade_dado_%d)", i, i, i,
              i, i, i);
        }
        if (BIT(CADS, i) && PIN_CDB) {
            P(", .cade_vld_%d(cade_vld_%d), .cade_fim_%d(cade_fim_%d)", i, i, i, i);
        }
    }
    if (TOMS) {
        P(",\n    .toma_dado(toma_dado)");
    }
    if (PIN_TMB) {
        P(", .toma_vld(toma_vld), .toma_fim(toma_fim)");
    }
    P(");\n\nendmodule\n\n");

    P("module %s_lean_step (\n\n", prname);
    emit_ports();
    P("wire ce, first, rq_ce, c_rst, itr_p, itr_s, req, chg_q, oen_q;\n");
    P("wire [%d:0] c_in, c_out;\nwire [%d:0] c_req, rq_a;\nwire [%d:0] c_oen, oen_a;\n", NU - 1,
      io - 1, oo - 1);
    P("wire [%d:0] valeu, taqui, vld, fim, taqui_h, vld_h, fim_h, valeu_s, taqui_s, vld_s, "
      "fim_s;\n",
      nl - 1);
    P("wire [%d:0] dado, dado_h, dado_s;\n", nl * NU - 1);
    for (i = 0; i < nl; i++) {
        P("assign valeu[%d] = ", i);
        if (BIT(TOMS, i)) {
            P("valeu_%d;\n", i);
        } else {
            P("1'b0;\n");
        }
        if (BIT(CADS, i)) {
            P("assign taqui[%d] = taqui_%d;\nassign dado[%d:%d] = cade_dado_%d;\n", i, i,
              (i + 1) * NU - 1, i * NU, i);
        } else {
            P("assign taqui[%d] = 1'b0;\nassign dado[%d:%d] = 0;\n", i, (i + 1) * NU - 1, i * NU);
        }
        if (BIT(CADS, i) && PIN_CDB) {
            P("assign vld[%d] = cade_vld_%d;\nassign fim[%d] = cade_fim_%d;\n", i, i, i, i);
        } else {
            P("assign vld[%d] = 1'b0;\nassign fim[%d] = 1'b0;\n", i, i);
        }
    }
    P("\n%s_lean_step_fast #(.N(%d), .NUBITS(%d), .NLINK(%d), .NCADS(%d'b", prname, CKSTEP, NU, nl,
      nl);
    for (i = nl - 1; i >= 0; i--) {
        P("%c", (PIN_CDB && BIT(CADS, i) && BIT(LSYNC, i)) ? '1' : '0');
    }
    P("))\n    fast(clk, rst, ce, first, rq_ce, req, %s, c_in, 1'b0, itr_p, taqui, dado, vld, fim, "
      "taqui_h, dado_h, vld_h, fim_h);\n",
      NIN > 0 ? "in_sig" : lit(0));
    P("%s_lean_step_hold #(.NUBITS(%d), .NLINK(%d), .HITR(0), .TOMS(%d'b", prname, NU, nl, nl);
    for (i = nl - 1; i >= 0; i--) {
        P("%c", BIT(TOMS, i) ? '1' : '0');
    }
    P("), .CADS(%d'b", nl);
    for (i = nl - 1; i >= 0; i--) {
        P("%c", BIT(CADS, i) ? '1' : '0');
    }
    P("), .LSYNC(%d'b", nl);
    for (i = nl - 1; i >= 0; i--) {
        P("%c", BIT(LSYNC, i) ? '1' : '0');
    }
    P("))\n    hold(clk, ce, rst, 1'b0, valeu, taqui_h, dado_h, vld_h, fim_h, c_rst, itr_s, "
      "valeu_s, taqui_s, dado_s, vld_s, fim_s);\n");
    if (NIN > 0) {
        P("%s_lean_step_req #(%d) rq(clk, rq_ce, c_rst, |c_req, c_req, req, rq_a);\nassign req_in "
          "= rq_a & {%d{req}};\n",
          prname, io, io);
    } else {
        P("assign req = 1'b0;\n");
    }
    P("%s_lean_step_out #(%d, %d) oreg(clk, ce, c_rst, |c_oen, 1'b0, c_out, c_oen, oen_q, chg_q, "
      "out_sig, oen_a);\n",
      prname, NU, oo);
    if (NOUT > 0) {
        P("assign out_en = oen_a & {%d{oen_q}};\n", oo);
    } else {
        P("assign c_oen = 1'b0;\n");
    }
    if (PIN_TMB) {
        P("wire c_vld;\nassign toma_vld = c_vld & first;\n");
    }
    P("\n%s_lean_core core(.ce(ce), .clk(clk), .rst(c_rst)", prname);
    if (NIN > 0) {
        P(", .in_sig(c_in), .req_in(c_req)");
    }
    P(", .out_sig(c_out)");
    if (NOUT > 0) {
        P(", .out_en(c_oen)");
    }
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) {
            P(",\n    .toma_%d(toma_%d), .valeu_%d(valeu_s[%d])", i, i, i, i);
        }
        if (BIT(CADS, i)) {
            P(",\n    .cade_%d(cade_%d), .taqui_%d(taqui_s[%d]), .cade_dado_%d(dado_s[%d:%d])", i,
              i, i, i, i, (i + 1) * NU - 1, i * NU);
        }
        if (BIT(CADS, i) && PIN_CDB) {
            P(", .cade_vld_%d(vld_s[%d]), .cade_fim_%d(fim_s[%d])", i, i, i, i);
        }
    }
    if (TOMS) {
        P(",\n    .toma_dado(toma_dado)");
    }
    if (PIN_TMB) {
        P(", .toma_vld(c_vld), .toma_fim(toma_fim)");
    }
    P(");\n\nendmodule\n\n");
}

enum { WH = 4096 };

static int wh_head[WH], *wh_next; // the wires by their text
static char **wh_text;

// The links (docs/design/toma-and-cade-links.md): my bit T of a link I
// write and C of one I read, and the partner's bit as I see it, through
// two flip-flops unless the link is #LKSYNC. The word offered stays in a
// register while it waits.
static void emit_links(void) {
    int i;
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) {
            P("reg rT%d = 1'b0;\nassign toma_%d = rT%d;\n", i, i, i);
            if (BIT(LSYNC, i)) {
                P("wire pc%d = valeu_%d;\n", i, i);
            } else {
                P("reg pa%d = 1'b0;\nreg pc%d = 1'b0;\nalways @(posedge clk) %sbegin pa%d <= "
                  "valeu_%d; pc%d <= pa%d; end\n",
                  i, i, ce_if(), i, i, i, i);
            }
        }
        if (BIT(CADS, i)) {
            P("reg rC%d = 1'b0;\nassign cade_%d = rC%d;\n", i, i, i);
            if (BIT(LSYNC, i)) {
                P("wire pt%d = taqui_%d;\n", i, i);
            } else {
                P("reg pb%d = 1'b0;\nreg pt%d = 1'b0;\nalways @(posedge clk) %sbegin pb%d <= "
                  "taqui_%d; pt%d <= pb%d; end\n",
                  i, i, ce_if(), i, i, i, i);
            }
        }
    }
    if (TOMS) {
        P("reg [%d:0] toma_dado_r = 0;\nassign toma_dado = toma_dado_r;\n", NU - 1);
    }
    if (PIN_TMB) {
        P("reg toma_vld_r = 1'b0;\nreg toma_fim_r = 1'b0;\nassign toma_vld = toma_vld_r;\nassign "
          "toma_fim = toma_fim_r;\n");
    }
    if (TOMS || CADS) {
        P("\n");
    }
}

// the bursts: where the next word is, how many are left, the last one read
static void emit_bursts(void) {
    int b, e;
    if (!has_burst) {
        return;
    }
    P("reg [%d:0] b_ptr = 0;\nreg [%d:0] b_cnt = 0;\nreg [%d:0] b_word = 0;\nreg b_vld = "
      "1'b0;\nwire b_act = (b_cnt != %d'd0) & ~b_cnt[%d];\n",
      BPW - 1, BCW - 1, NU - 1, BCW, BCW - 1);
    // the link bursts: a word offered and not taken yet; the first word
    // went and, on a _sync link, the rest stream; the word at the pointer
    // is out of a registered memory; the reader takes no more; the
    // stream's word on its way is the last
    if (PIN_TMB || PIN_CDB) {
        P("reg b_wt = 1'b0;\nreg b_hs = 1'b0;\nreg b_rdy = 1'b0;\nreg b_stop = 1'b0;\nreg "
          "b_lst = 1'b0;\n");
    }
    // a burst cade takes a word: the partner offers one, or, on a _sync
    // link past the first word, its valid bit is up
    for (b = 0; b < nblk; b++) {
        if (!blks[b].reach) {
            continue;
        }
        for (e = blks[b].e0; e < blks[b].e1; e++) {
            if (effs[e].k == E_CDB) {
                int k = effs[e].at;
                P("wire bt%d = ~b_stop & b_act & ((pt%d != rC%d)", e, k, k);
                if (BIT(LSYNC, k)) {
                    P(" | (b_hs & cade_vld_%d)", k);
                }
                P(");\n");
            }
        }
    }
    P("\n");
}

// the state, the registers
static void emit_registers(void) {
    int n, i;
    int SPW = clog2(DDEPTH + 1);
    int RPW = clog2(SDEPTH + 1);
    P("reg [%d:0] st = 0;\n", STW - 1);
    if (has_acc) {
        P("reg [%d:0] acc = 0;\n", NU - 1);
    }
    if (sk_fixed) {
        for (i = 0; i < sk_max; i++) {
            P("reg [%d:0] sk%d = 0;\n", (sk_bits && sk_bits[i] > 0) ? sk_bits[i] - 1 : NU - 1, i);
        }
    } else if (has_stk) {
        P("reg [%d:0] stk [0:%d];\nreg [%d:0] sp = 0;\n", NU - 1, DDEPTH - 1, SPW - 1);
    }
    if (has_ret) {
        if (SDEPTH > 1) {
            P("reg [%d:0] rstk [0:%d];\nreg [%d:0] rsp = 0;\n", STW - 1, SDEPTH - 1, RPW - 1);
        } else {
            P("reg [%d:0] ret0 = 0;\n", STW - 1);
        }
    }
    if (out_width() < NU) {
        P("reg [%d:0] out_q = 0;\nwire [%d:0] out_r = {{%d{out_q[%d]}}, out_q};\n", out_width() - 1,
          NU - 1, NU - out_width(), out_width() - 1);
    } else {
        P("reg [%d:0] out_r = 0;\n", NU - 1);
    }
    if (NOUT > 0) {
        P("reg [%d:0] out_en_r = 0;\n", NOUT - 1);
    }
    // A variable is v<address>. One that needs fewer bits than the word has
    // a register r<address> of those bits, and v<address> is it with zeros above
    n_vars = 0;
    for (i = 0; i < NVARS; i++) {
        int w = v_bits[i];
        u64 init = v_init(i);
        if (!is_reg(i)) {
            continue;
        }
        if (w > 0 && w < NU && v_neg[i]) {
            P("reg [%d:0] r%d = %d'h%llx;\nwire [%d:0] v%d = {{%d{r%d[%d]}}, r%d};", w - 1, i, w,
              (unsigned long long)(init & ((1ull << w) - 1)), NU - 1, i, NU - w, i, w - 1, i);
        } else if (w > 0 && w < NU) {
            P("reg [%d:0] r%d = %d'h%llx;\nwire [%d:0] v%d = {%d'd0, r%d};", w - 1, i, w,
              (unsigned long long)(init & ((1ull << w) - 1)), NU - 1, i, NU - w, i);
        } else {
            P("reg [%d:0] v%d = %s;", NU - 1, i, lit(init));
        }
        if (v_orig[i] >= MDATAS) {
            P("   // the base of %s", arrs[i - MDATAS].name);
        }
        P("\n");
        n_vars += (w > 0 && w < NU) ? w : NU;
    }
    for (n = 0; n < n_temps; n++) {
        if (t_bits[n] < NU && t_sg[n]) {
            P("reg [%d:0] q%d = 0;\nwire [%d:0] t%d = {{%d{q%d[%d]}}, q%d};\n", t_bits[n] - 1, n,
              NU - 1, n, NU - t_bits[n], n, t_bits[n] - 1, n);
        } else if (t_bits[n] < NU) {
            P("reg [%d:0] q%d = 0;\nwire [%d:0] t%d = {%d'd0, q%d};\n", t_bits[n] - 1, n, NU - 1, n,
              NU - t_bits[n], n);
        } else {
            P("reg [%d:0] t%d = 0;\n", NU - 1, n);
        }
    }
    P("\n");
}

// the memories
static void emit_memories(void) {
    int i, a;
    n_arr_used = 0;
    n_arr_bits = 0;
    for (a = 0; a < narr; a++) {
        Arr *A = &arrs[a];
        int aw = clog2(A->size) ? clog2(A->size) : 1, zero = 1, dw;
        if (!A->used) {
            continue;
        }
        dw = aw_of(a);
        n_arr_used++;
        n_arr_bits += A->size * dw;
        // a write is never in the step of a read's address: what a memory gives
        // for the address it is writing does not matter
        if (SIZE && !A->async && A->size <= 64) {
            P("(* ramstyle = \"MLAB, no_rw_check\" *) ");
        }
        P("reg [%d:0] %s [0:%d];\n", dw - 1, A->name, A->size - 1);
        P("wire [%d:0] %s_ra;\n", aw - 1, A->name);
        if (dw == NU) {
            if (A->async) {
                P("wire [%d:0] %s_rd = %s[%s_ra];\n", NU - 1, A->name, A->name, A->name);
            } else {
                P("reg [%d:0] %s_rd = 0;\nalways @(posedge clk) %s%s_rd <= %s[%s_ra];\n", NU - 1,
                  A->name, ce_if(), A->name, A->name, A->name);
            }
        } else {
            if (A->async) {
                P("wire [%d:0] %s_rw = %s[%s_ra];\n", dw - 1, A->name, A->name, A->name);
            } else {
                P("reg [%d:0] %s_rw = 0;\nalways @(posedge clk) %s%s_rw <= %s[%s_ra];\n", dw - 1,
                  A->name, ce_if(), A->name, A->name, A->name);
            }
            if (a_neg[a]) {
                P("wire [%d:0] %s_rd = {{%d{%s_rw[%d]}}, %s_rw};\n", NU - 1, A->name, NU - dw,
                  A->name, dw - 1, A->name);
            } else {
                P("wire [%d:0] %s_rd = {%d'd0, %s_rw};\n", NU - 1, A->name, NU - dw, A->name);
            }
        }
        for (i = 0; i < A->size; i++) {
            if (dmem[A->base + i] != 0) {
                zero = 0;
            }
        }
        if (zero) {
            P("integer %s_i;\ninitial for (%s_i = 0; %s_i < %d; %s_i = %s_i + 1) %s[%s_i] = "
              "%d'd0;\n",
              A->name, A->name, A->name, A->size, A->name, A->name, A->name, A->name, dw);
        } else {
            P("initial begin\n");
            for (i = 0; i < A->size; i++) {
                P("    %s[%d] = %d'h%llx;\n", A->name, i, dw,
                  (unsigned long long)(dmem[A->base + i] & (~0ull >> (64 - dw))));
            }
            P("end\n");
        }
        if (A->written) {
            P("wire %s_we;\nwire [%d:0] %s_wa;\nwire [%d:0] %s_wd;\n", A->name, aw - 1, A->name,
              dw - 1, A->name);
            P("always @(posedge clk) %sif (%s_we) %s[%s_wa] <= %s_wd;\n", ce_if(), A->name, A->name,
              A->name, A->name);
        }
        P("\n");
    }
}

// what the states share: the multiplier, the adder, the floating-point unit
static void emit_units(void) {
    int b, n, i;
    if (has_mul) {
        mul_widths();
        P("wire [%d:0] mul_a;\nwire [%d:0] mul_b;\n", MAW - 1, MBW - 1);
        if (has_mlh) {
            P("wire signed [%d:0] mul_w = $signed(mul_a) * $signed(mul_b);\nwire [%d:0] mul_p = "
              "mul_w[%d:0];\n\n",
              2 * NU - 1, NU - 1, NU - 1);
        } else if (MAW < NU || MBW < NU) {
            P("wire signed [%d:0] mul_w = $signed(mul_a) * $signed(mul_b);\nwire signed [%d:0] "
              "mul_p = mul_w;\n\n",
              MAW + MBW - 1, NU - 1);
        } else {
            P("wire [%d:0] mul_p = mul_a * mul_b;\n\n", NU - 1);
        }
    }
    if (has_add) {
        AAW = 1;
        for (b = 0; b < nblk; b++) {
            if (blks[b].reach) {
                for (n = blks[b].n0; n < blks[b].n1; n++) {
                    if (nodes[n].need && add_shared(n) && op_width(n, nd_bits[n]) > AAW) {
                        AAW = op_width(n, nd_bits[n]);
                    }
                }
            }
        }
        P("wire [%d:0] add_a;\nwire [%d:0] add_b;\nwire add_ci;\nwire signed [%d:0] add_y = add_a "
          "+ add_b + add_ci;\nwire signed [%d:0] add_p = add_y;\n\n",
          AAW - 1, AAW - 1, AAW - 1, NU - 1);
    }
    if (has_ula) {
        P("wire [5:0] fpu_op;\nwire [%d:0] fpu_a;\nwire [%d:0] fpu_b;\nwire [%d:0] fpu_y;\n",
          NU - 1, NU - 1, NU - 1);
        P("%s_lean_ula #(.NUBITS(%d), .NBMANT(%d), .NBEXPO(%d), .NUGAIN(1), .FROUND(%d)", prname,
          NU, NBMANT, NBEXPO, FROUND);
        for (i = 0; i < NOPCODES + 8; i++) {
            if (ula_has[i]) {
                P(", .%s(1)", ula_param(i));
            }
        }
        P(")\n    fpu (.op(fpu_op), .in1(fpu_a), .in2(fpu_b), .out(fpu_y), .out_fast(), .fj_ok(), "
          ".fj_nz(), .fi_ok(), .fi_idx(), .clk(clk), .ce(%s), .inc(1'b0));\n\n",
          CKSTEP > 1 ? "ce" : "1'b1");
    }
}

// the operations, a wire each
static void emit_operations(void) {
    int b, n;
    int SPW = clog2(DDEPTH + 1);
    if (SIZE) {
        wire_of = zalloc(((size_t)nnode + 1) * sizeof *wire_of);
        wh_next = zalloc(((size_t)nnode + 1) * sizeof *wh_next);
        wh_text = zalloc(((size_t)nnode + 1) * sizeof *wh_text);
        for (n = 0; n < nnode; n++) {
            wire_of[n] = n;
        }
        for (n = 0; n < WH; n++) {
            wh_head[n] = -1;
        }
    }
    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        if (!B->reach) {
            continue;
        }
        for (n = B->n0; n < B->n1; n++) {
            Node *N = &nodes[n];
            if (!N->need && N->k != K_IN && N->k != K_CAD && N->k != K_BWORD) {
                continue;
            }
            switch (N->k) {
            case K_STKIN:
                if (sk_fixed) {
                    P("wire [%d:0] n%d = sk%d;\n", NU - 1, n, sk_at[b] - 1 - (int)N->val);
                } else {
                    P("wire [%d:0] n%d = stk[sp - %d'd%d];\n", NU - 1, n, SPW, (int)N->val + 1);
                }
                break;
            case K_IN:
                P("wire [%d:0] n%d = in_sig;\n", NU - 1, n);
                break;
            case K_CAD:
                P("wire [%d:0] n%d = cade_dado_%d;\n", NU - 1, n, (int)N->val);
                break;
            case K_BWORD:
                P("wire [%d:0] n%d = b_word;\n", NU - 1, n);
                break;
            case K_ARD:
                if (SIZE) { // one wire for every read of the array
                    int x;
                    for (x = 0; x < n; x++) {
                        if (nodes[x].k == K_ARD && nodes[x].arr == N->arr && nodes[x].need) {
                            break;
                        }
                    }
                    if (x < n) {
                        wire_of[n] = x;
                        break;
                    }
                }
                P("wire [%d:0] n%d = %s_rd;\n", NU - 1, n, arrs[N->arr].name);
                break;
            case K_OP2:
            case K_OP1:
                if (SIZE) {
                    char *t = zalloc(CAP);
                    unsigned h = 5381;
                    int x;
                    cap = t;
                    node_expr(n);
                    cap = NULL;
                    for (x = 0; t[x]; x++) {
                        h = h * 33 + (unsigned char)t[x];
                    }
                    h %= WH;
                    for (x = wh_head[h]; x >= 0; x = wh_next[x]) {
                        if (!strcmp(wh_text[x], t)) {
                            break;
                        }
                    }
                    if (x >= 0 && strlen(t) < CAP - 1) {
                        wire_of[n] = x;
                        free(t);
                        break;
                    }
                    wh_text[n] = t;
                    wh_next[n] = wh_head[h];
                    wh_head[h] = n;
                    P("wire [%d:0] n%d = %s;\n", NU - 1, n, t);
                    break;
                }
                P("wire [%d:0] n%d = ", NU - 1, n);
                node_expr(n);
                P(";\n");
                break;
            }
        }
    }
    P("\n");
}

// the ports of each memory, by state
static void emit_memory_ports(Site *st) {
    int b, n, e, a, ns;
    char lhs[1100];
    for (a = 0; a < narr; a++) {
        Arr *A = &arrs[a];
        int aw = clog2(A->size) ? clog2(A->size) : 1;
        if (!A->used) {
            continue;
        }
        ns = 0;
        for (b = 0; b < nblk; b++) {
            if (!blks[b].reach) {
                continue;
            }
            for (n = blks[b].n0; n < blks[b].n1; n++) {
                if (nodes[n].need && nodes[n].k == K_ARD && nodes[n].arr == a &&
                    !site_cmp(st, ns, b, nodes[n].astep, nodes[n].a)) {
                    st[ns].burst = 0;
                    st[ns].blk = b;
                    st[ns].step = nodes[n].astep;
                    st[ns].n1 = nodes[n].a;
                    ns++;
                }
            }
            for (e = blks[b].e0; e < blks[b].e1; e++) { // a burst out reads at its pointer
                if ((effs[e].k == E_BOT || effs[e].k == E_TMB) && effs[e].arr == a) {
                    st[ns].burst = 0;
                    st[ns].blk = b;
                    st[ns].step = effs[e].wstep;
                    st[ns].n1 = N_BPTR;
                    ns++;
                }
            }
        }
        snprintf(lhs, sizeof lhs, "%s_ra", A->name);
        mux(lhs, "", aw, st, ns, M_N1, aw);
        if (!A->written) {
            continue;
        }
        ns = 0;
        for (b = 0; b < nblk; b++) {
            if (!blks[b].reach) {
                continue;
            }
            for (e = blks[b].e0; e < blks[b].e1; e++) {
                if (effs[e].k == E_AWR && effs[e].at == a) {
                    st[ns].burst = 0;
                    st[ns].blk = b;
                    st[ns].step = effs[e].step;
                    st[ns].n1 = effs[e].idx;
                    st[ns].n2 = effs[e].val;
                    ns++;
                } else if (effs[e].k == E_BIN && effs[e].arr == a) {
                    st[ns].burst = 1;
                    st[ns].blk = b;
                    st[ns].step = effs[e].wstep;
                    st[ns].n1 = N_BPTR;
                    st[ns].n2 = N_IN;
                    ns++;
                } else if (effs[e].k == E_CDB && effs[e].arr == a) {
                    st[ns].burst = 2;
                    st[ns].e = e;
                    st[ns].blk = b;
                    st[ns].step = effs[e].wstep;
                    st[ns].n1 = N_BPTR;
                    st[ns].n2 = N_CADW;
                    ns++;
                }
            }
        }
        snprintf(lhs, sizeof lhs, "%s_we", A->name);
        mux(lhs, "~rst & ", 1, st, ns, M_ONE, 0);
        snprintf(lhs, sizeof lhs, "%s_wa", A->name);
        mux(lhs, "", aw, st, ns, M_N1, aw);
        snprintf(lhs, sizeof lhs, "%s_wd", A->name);
        mux(lhs, "", aw_of(a), st, ns, M_N2, aw_of(a) < NU ? aw_of(a) : 0);
    }
}

// the multiplier's operands, by state
static void emit_mul_ports(Site *st) {
    int b, n, ns;
    if (!has_mul) {
        return;
    }
    ns = 0;
    for (b = 0; b < nblk; b++) {
        if (!blks[b].reach) {
            continue;
        }
        for (n = blks[b].n0; n < blks[b].n1; n++) {
            if (nodes[n].need && nodes[n].k == K_OP2 &&
                (nodes[n].op == MLT || nodes[n].op == MLH) && !mul_seen(b, n)) {
                st[ns].burst = 0;
                st[ns].blk = b;
                st[ns].step = nodes[n].step;
                mul_order(n, &st[ns].n1, &st[ns].n2);
                ns++;
            }
        }
    }
    mux("mul_a", "", MAW, st, ns, M_N1, MAW < NU ? MAW : 0);
    mux("mul_b", "", MBW, st, ns, M_N2, MBW < NU ? MBW : 0);
}

// the adder's
static void emit_add_ports(Site *st) {
    int b, n, i, ns;
    if (!has_add) {
        return;
    }
    Site *sc = zalloc(((size_t)nnode + 2) * sizeof *sc);
    int nc = 0;
    ns = 0;
    for (b = 0; b < nblk; b++) {
        if (!blks[b].reach) {
            continue;
        }
        for (n = blks[b].n0; n < blks[b].n1; n++) {
            Node *N = &nodes[n];
            int x = N->a, y = N->b;
            if (!N->need || !add_shared(n)) {
                continue;
            }
            if (N->op == ADD && ((nodes[y].k == K_VAR && nodes[x].k != K_VAR) ||
                                 (nodes[x].k == K_OP2 && nodes[x].op == MLT))) {
                x = N->b;
                y = N->a;
            } // the products on one side
            st[ns].burst = 0;
            st[ns].blk = b;
            st[ns].step = N->step;
            st[ns].n1 = x;
            st[ns].n2 = y;
            st[ns].inv = N->op == O_SUB;
            if (st[ns].inv) {
                sc[nc++] = st[ns];
            }
            ns++;
        }
    }
    mux("add_a", "", AAW, st, ns, M_N1, AAW < NU ? AAW : 0);
    mux("add_b", "", AAW, st, ns, M_N2, AAW < NU ? AAW : 0);
    mux("add_ci", "", 1, sc, nc, M_CIN, 0);
    for (i = 0; i < ns; i++) {
        st[i].inv = 0;
    }
    free(sc);
}

// The floating-point unit's operation by state (0 where nothing uses it), and its
// operands in the step an operation starts: a one-operand operation
// takes it where the accumulator was, in2
static void emit_ula_ports(Site *st) {
    int b, n, ns;
    if (!has_ula) {
        return;
    }
    Site *so = zalloc((2 * (size_t)nnode + 2) * sizeof *so);
    int nso = 0;
    ns = 0;
    for (b = 0; b < nblk; b++) {
        if (!blks[b].reach) {
            continue;
        }
        for (n = blks[b].n0; n < blks[b].n1; n++) {
            Node *N = &nodes[n];
            int start, lat, c;
            if (!N->need || (N->k != K_OP1 && N->k != K_OP2) ||
                !(c = ula_code(N->op, &start, &lat))) {
                continue;
            }
            if (lat && start) {
                so[nso].blk = b;
                so[nso].step = N->astep;
                so[nso].n1 = start;
                nso++;
            }
            so[nso].blk = b;
            so[nso].step = N->step;
            so[nso].n1 = c;
            nso++;
            st[ns].burst = 0;
            st[ns].blk = b;
            st[ns].step = N->astep;
            st[ns].n1 = (N->k == K_OP2) ? N->a : -1;
            st[ns].n2 = (N->k == K_OP2) ? N->b : N->a;
            ns++;
        }
    }
    mux("fpu_op", "", 6, so, nso, M_CODE, 0);
    mux("fpu_a", "", NU, st, ns, M_N1, 0);
    mux("fpu_b", "", NU, st, ns, M_N2, 0);
    free(so);
}

// the input requests: none under reset, as the first state may read and the
// word would be lost
static void emit_requests(Site *st) {
    int b, e, i, ns;
    char lhs[1100];
    if (NIN > 0) {
        for (i = 0; i < NIN; i++) {
            ns = 0;
            for (b = 0; b < nblk; b++) {
                if (!blks[b].reach) {
                    continue;
                }
                for (e = blks[b].e0; e < blks[b].e1; e++) {
                    if (effs[e].k == E_IN && effs[e].at == i) {
                        st[ns].burst = 0;
                        st[ns].blk = b;
                        st[ns].step = effs[e].step;
                        ns++;
                    } else if (effs[e].k == E_BIN && effs[e].at == i) {
                        st[ns].burst = 1;
                        st[ns].blk = b;
                        st[ns].step = effs[e].wstep;
                        ns++;
                    }
                }
            }
            snprintf(lhs, sizeof lhs, "req_in[%d]", i);
            mux(lhs, "~rst & ", 1, st, ns, M_ONE, 0);
        }
    }
    P("assign out_sig = out_r;\n");
    if (NOUT > 0) {
        P("assign out_en = out_en_r;\n");
    }
    P("\n");
}

// A burst: a word a clock while there are words left, and
// the step ends when the last one is through
static void burst_step(int e) {
    Eff *E = &effs[e];
    int sync = (E->k == E_BOT) && !arrs[E->arr].async;
    P("        if (b_act) begin\n            b_ptr <= b_ptr + %d'd1;\n            "
      "b_cnt <= b_cnt - %d'd1;\n",
      BPW, BCW);
    if (E->k == E_BIN) {
        P("            b_word <= in_sig;\n");
    }
    if (E->k == E_BOT && !sync) {
        P("            out_r <= %s_rd;\n", arrs[E->arr].name);
        if (E->at < NOUT) {
            P("            out_en_r[%d] <= 1'b1;\n", E->at);
        }
    }
    P("        end\n");
    if (sync) {
        // a registered memory gives the word a clock after its address
        P("        b_vld <= b_act;\n        if (b_vld) begin\n            out_r <= "
          "%s_rd;\n",
          arrs[E->arr].name);
        if (E->at < NOUT) {
            P("            out_en_r[%d] <= 1'b1;\n", E->at);
        }
        P("        end\n        if (~b_act & ~b_vld) begin\n");
    } else {
        P("        if (~b_act) begin\n");
    }
}

// A burst toma (burst.md section 11): each word offered by
// flipping T, with the last-word bit, and taken when the
// partner's C follows; on a _sync link, after the first, the
// rest a word a clock with the valid bit
static void burst_toma_step(int e) {
    Eff *E = &effs[e];
    int k = E->at, sync = !arrs[E->arr].async, ls = BIT(LSYNC, k);
    const char *rd = arrs[E->arr].name;
    P("        if (~b_hs) begin\n            if (b_wt) begin\n                if "
      "(pc%d == rT%d) begin\n",
      k, k);
    P("                    b_wt <= 1'b0;\n                    b_cnt <= b_cnt - "
      "%d'd1;\n                    b_ptr <= b_ptr + %d'd1;\n                    "
      "b_rdy <= 1'b0;\n",
      BCW, BPW);
    if (ls) {
        P("                    if (b_cnt != %d'd1) b_hs <= 1'b1;\n", BCW);
    }
    P("                end\n            end else if (b_act) begin\n");
    if (sync) {
        P("                if (~b_rdy) b_rdy <= 1'b1; else begin\n");
    } else {
        P("                begin\n");
    }
    P("                    toma_dado_r <= %s_rd;\n                    toma_fim_r "
      "<= (b_cnt == %d'd1);\n                    rT%d <= ~rT%d;\n                  "
      "  b_wt <= 1'b1;\n                end\n",
      rd, BCW, k, k);
    P("            end\n        end else begin\n");
    if (sync) {
        P("            b_vld <= b_act;\n            b_lst <= (b_cnt == %d'd1);\n", BCW);
        P("            if (b_act) begin\n                b_ptr <= b_ptr + %d'd1;\n "
          "               b_cnt <= b_cnt - %d'd1;\n            end\n",
          BPW, BCW);
        P("            if (b_vld) begin\n                toma_dado_r <= %s_rd;\n   "
          "             toma_vld_r <= 1'b1;\n                toma_fim_r <= "
          "b_lst;\n            end\n",
          rd);
    } else {
        P("            if (b_act) begin\n                toma_dado_r <= %s_rd;\n   "
          "             toma_vld_r <= 1'b1;\n                toma_fim_r <= (b_cnt "
          "== %d'd1);\n",
          rd, BCW);
        P("                b_ptr <= b_ptr + %d'd1;\n                b_cnt <= b_cnt "
          "- %d'd1;\n            end\n",
          BPW, BCW);
    }
    P("        end\n        if (~b_wt & ~b_act%s) begin\n", sync ? " & ~b_vld" : "");
}

// A burst cade: a word taken goes to the pointer; it stops
// at its count or at the partner's last word
static void burst_cade_step(int e) {
    Eff *E = &effs[e];
    int k = E->at, ls = BIT(LSYNC, k);
    P("        if (bt%d) begin\n            b_ptr <= b_ptr + %d'd1;\n            "
      "b_cnt <= b_cnt - %d'd1;\n            b_word <= cade_dado_%d;\n",
      e, BPW, BCW, k);
    P("            if (pt%d != rC%d) begin\n                rC%d <= ~rC%d;\n", k, k, k, k);
    if (ls) {
        P("                b_hs <= 1'b1;\n");
    }
    P("            end\n            if (cade_fim_%d | (b_cnt == %d'd1)) b_stop <= "
      "1'b1;\n        end\n",
      k, BCW);
    P("        if (b_stop | ~b_act");
    if (ls) {
        P(" | (b_hs & cade_fim_%d & ~cade_vld_%d)", k, k);
    }
    P(") begin\n");
}

// A step that waits for a link's partner: nothing happens until it answers.
// Returns whether step s of block b is one, or a burst's
static int emit_waits(int b, int s) {
    int e;
    Blk *B = &blks[b];
    int waits = 0;
    for (e = B->e0; e < B->e1; e++) {
        Eff *E = &effs[e];
        if (E->k == E_TOM && E->wstep == s) {
            P("        if (pc%d == rT%d) begin   // taken\n", E->at, E->at);
            waits = 1;
        }
        if (E->k == E_CAD && E->wstep == s) {
            P("        if (pt%d != rC%d) begin   // offered\n        rC%d <= ~rC%d;\n", E->at,
              E->at, E->at, E->at);
            waits = 1;
        }
        if ((E->k == E_BOT || E->k == E_BIN) && E->wstep == s) {
            burst_step(e);
            waits = 1;
        }
        if (E->k == E_TMB && E->wstep == s) {
            burst_toma_step(e);
            waits = 1;
        }
        if (E->k == E_CDB && E->wstep == s) {
            burst_cade_step(e);
            waits = 1;
        }
    }
    return waits;
}

// what step s of block b leaves: values kept for later steps, variables, outputs, links
static void emit_effects(int b, int s) {
    int n, e;
    Blk *B = &blks[b];
    for (n = B->n0; n < B->n1; n++) {
        if (nodes[n].temp && nodes[n].step == s) {
            int w = dry ? NU : t_bits[nodes[n].treg];
            if (w < NU) {
                P("        q%d <= %s;\n", nodes[n].treg, low_bits(n, s, w));
            } else {
                P("        t%d <= n%d;\n", nodes[n].treg, wire_of ? wire_of[n] : n);
            }
        }
    }
    for (e = B->e0; e < B->e1; e++) {
        Eff *E = &effs[e];
        if (E->step != s) {
            continue;
        }
        if (E->k == E_VARW && E->live) {
            put_var(e, s);
        }
        if (E->k == E_OUT) {
            int w = out_width();
            if (w >= NU) {
                P("        out_r <= %s;\n", ref(E->val, s));
            } else if (nodes[E->val].k == K_CONST) {
                P("        out_q <= %d'h%llx;\n", w,
                  (unsigned long long)(nodes[E->val].val & ((1ull << w) - 1)));
            } else {
                P("        out_q <= %s;\n", low_bits(E->val, s, w));
            }
            if (NOUT > 0 && E->at < NOUT) {
                P("        out_en_r[%d] <= 1'b1;\n", E->at);
            }
        }
        if (E->k == E_TOM) {
            P("        toma_dado_r <= %s;\n        rT%d <= ~rT%d;\n", ref(E->val, s), E->at, E->at);
            if (PIN_TMB) {
                P("        toma_fim_r <= 1'b0;\n");
            }
        }
        if (E->k >= E_BOT) {
            P("        b_ptr <= %d'd%llu;\n", BPW,
              (unsigned long long)(nodes[E->idx].val & (~0ull >> (64 - BPW))));
            if (BCW < NU) {
                P("        b_cnt <= %d'd%llu;\n", BCW, (unsigned long long)nodes[E->val].val);
            } else {
                P("        b_cnt <= %s;\n", ref(E->val, s));
            }
            P("        b_vld <= 1'b0;\n");
            if (E->k == E_BIN || E->k == E_CDB) {
                P("        b_word <= %s;\n", lit(nodes[E->aux].val));
            }
            if (E->k == E_TMB || E->k == E_CDB) {
                P("        b_wt <= 1'b0;\n        b_hs <= 1'b0;\n        b_rdy <= 1'b0;\n  "
                  "      b_stop <= 1'b0;\n");
            }
        }
    }
}

// the last step of block b: the accumulator, the stack, and the state that follows
static void emit_exit(int b, int s) {
    int i;
    int SPW = clog2(DDEPTH + 1);
    int RPW = clog2(SDEPTH + 1);
    Blk *B = &blks[b];
    if (has_acc && B->live_out && B->accout >= 0 && B->accout != B->accin) {
        P("        acc <= %s;\n", ref(B->accout, s));
    }
    if (B->npush || B->npop) {
        for (i = 0; i < B->npush; i++) {
            int d = i - B->npop;
            if (sk_fixed) {
                P("        sk%d <= %s;\n", sk_at[b] + d, ref(B->push[i], s));
                continue;
            }
            if (d < 0) {
                P("        stk[sp - %d'd%d] <= %s;\n", SPW, -d, ref(B->push[i], s));
            } else {
                P("        stk[sp + %d'd%d] <= %s;\n", SPW, d, ref(B->push[i], s));
            }
        }
        if (sk_fixed)
            ;
        else if (B->npush > B->npop) {
            P("        sp <= sp + %d'd%d;\n", SPW, B->npush - B->npop);
        } else if (B->npush < B->npop) {
            P("        sp <= sp - %d'd%d;\n", SPW, B->npop - B->npush);
        }
    }
    switch (B->term) {
    case T_FALL:
        leave_to(B->next, state_of(b, s));
        break;
    case T_JMP:
        leave_to(B->target, state_of(b, s));
        break;
    case T_COND: {
        if (absorbed[thread_of(B->target)] || absorbed[thread_of(B->next)]) {
            P("        if (%s == %s) begin\n", ref(B->cond, s), lit(0));
            leave_to(B->condz ? B->target : B->next, state_of(b, s));
            P("        end else begin\n");
            leave_to(B->condz ? B->next : B->target, state_of(b, s));
            P("        end\n");
            break;
        }
        int tz = state_of(thread_of(B->target), 0), tn = state_of(thread_of(B->next), 0);
        if (!B->condz) {
            int t = tz;
            tz = tn;
            tn = t;
        } // tz: when the word is 0
        if (SIZE && tn == state_of(b, s) + 1) {
            P("        if (%s == %s) st <= %d'd%d;\n", ref(B->cond, s), lit(0), STW, tz);
        } else if (SIZE && tz == state_of(b, s) + 1) {
            P("        if (%s != %s) st <= %d'd%d;\n", ref(B->cond, s), lit(0), STW, tn);
        } else {
            P("        st <= (%s == %s) ? %d'd%d : %d'd%d;\n", ref(B->cond, s), lit(0), STW, tz,
              STW, tn);
        }
        break;
    }
    case T_CALL:
        if (SDEPTH > 1) {
            P("        rstk[rsp] <= %d'd%d;\n        rsp <= rsp + %d'd1;\n", STW,
              state_of(thread_of(B->next), 0), RPW);
        } else {
            P("        ret0 <= %d'd%d;\n", STW, state_of(thread_of(B->next), 0));
        }
        go_to(state_of(thread_of(B->target), 0), state_of(b, s));
        break;
    case T_RET:
        if (SDEPTH > 1) {
            P("        st <= rstk[rsp - %d'd1];\n        rsp <= rsp - %d'd1;\n", RPW, RPW);
        } else {
            P("        st <= ret0;\n");
        }
        break;
    }
}

// the state machine
static void emit_machine(void) {
    int b, i, s;
    int SPW = clog2(DDEPTH + 1);
    int RPW = clog2(SDEPTH + 1);
    P("always @(posedge clk) %sbegin\n", ce_if());
    if (NOUT > 0) {
        P("    out_en_r <= %d'd0;\n", NOUT);
    }
    if (PIN_TMB) {
        P("    toma_vld_r <= 1'b0;\n");
    }
    P("    if (rst) begin\n        st <= %d'd%d;\n", STW, state_of(0, 0));
    if (has_acc) {
        P("        acc <= %s;\n", lit(0));
    }
    if (has_stk && !sk_fixed) {
        P("        sp <= %d'd0;\n", SPW);
    }
    if (has_ret && SDEPTH > 1) {
        P("        rsp <= %d'd0;\n", RPW);
    }
    for (i = 0; i < 64; i++) {
        if (BIT(TOMS, i)) {
            P("        rT%d <= 1'b0;\n", i);
        }
        if (BIT(CADS, i)) {
            P("        rC%d <= 1'b0;\n", i);
        }
    }
    if (has_burst) {
        P("        b_cnt <= %d'd0;\n        b_vld <= 1'b0;\n", BCW);
    }
    if (PIN_TMB) {
        P("        toma_fim_r <= 1'b0;\n");
    }
    // --size: a state goes to the one after it unless it says another, which
    // is a counter and a few jumps instead of a word chosen among every state
    if (SIZE) {
        P("    end else begin st <= st + %d'd1; case (st)\n", STW);
    } else {
        P("    end else case (st)\n");
    }
    for (b = 0; b < nblk; b++) {
        Blk *B = &blks[b];
        if (!B->reach || absorbed[b]) {
            continue;
        }
        for (s = 0; s < B->nsteps; s++) {
            int last = (s == B->nsteps - 1), waits = 0;
            P("    %d'd%d: begin   // instructions %d to %d", STW, state_of(b, s), B->first,
              B->last);
            if (B->nsteps > 1) {
                P(", step %d", s);
            }
            P("\n");
            waits = emit_waits(b, s);
            emit_effects(b, s);
            if (!last) {
                go_to(state_of(b, s + 1), state_of(b, s));
                P("%s    end\n", wait_end(waits));
                continue;
            }
            emit_exit(b, s);
            P("%s    end\n", wait_end(waits));
        }
    }
    P("    default: st <= %d'd%d;\n", STW, state_of(0, 0));
    P("    endcase\n%send\n\nendmodule\n", SIZE ? "    end\n" : "");
}

void emit(void) {
    Site *st = zalloc((2 * (size_t)nnode + (size_t)neff + 2) * sizeof *st);

    mux_n = 0;

    P("// %s_lean.sv -- the dedicated circuit of %s, written by leancomp %s (#266).\n", prname,
      prname, YANC_VERSION);
    P("// It does on the ports what the processor in %s.sv does, with no processor:\n", prname);
    P("// the same values in the same order, in fewer cycles. Not to be edited:\n");
    P("// run yanc again.\n\n");
    if (CKSTEP > 1) {
        emit_step_top();
        P("module %s_lean_core (\n\ninput  ce,\n", prname);
        emit_ports();
    } else {
        P("module %s_lean (\n\n", prname);
        emit_ports();
    }

    emit_links();
    emit_bursts();
    emit_registers();
    emit_memories();
    emit_units();
    emit_operations();
    emit_memory_ports(st);
    emit_mul_ports(st);
    emit_add_ports(st);
    emit_ula_ports(st);
    P("\n");
    emit_requests(st);
    emit_machine();
    if (has_ula) {
        copy_ula();
    }
    if (CKSTEP > 1) {
        copy_step();
    }
    free(st);
}
