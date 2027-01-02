// ****************************************************************************
// Main multiplexer ***********************************************************
// ****************************************************************************

// Simulation-visibility guard: the rounding-error block at the bottom of this
// file (real-valued ULA taps + delta_int/delta_float) is waveform-only. Compile
// it for Icarus (predefines __ICARUS__) and for Verilator with +define+YANC_TRACE,
// never for synthesis. Verilog `ifdef has no OR, so fold both into YANC_SIM_VIS.
`ifdef __ICARUS__
`ifndef YANC_SIM_VIS
`define YANC_SIM_VIS
`endif
`endif
`ifdef YANC_TRACE
`ifndef YANC_SIM_VIS
`define YANC_SIM_VIS
`endif
`endif

// selects which operation goes to the output ---------------------------------

module ula_mux #(
    parameter int NUBITS = 32,
    // the operations the program has (the ula's parameters): an input is built
    // into the mux only when its operation is there
    parameter int ADD = 0,
    parameter int F_ADD = 0,
    parameter int MLT = 0,
    parameter int F_MLT = 0,
    parameter int DIV = 0,
    parameter int F_DIV = 0,
    parameter int MOD = 0,
    // #PIPELN option 2: MLT and MLH keep the acc, their product comes a cycle later (ula)
    parameter bit MLT2 = 1'b0,
    // #PIPELN option 4: a normalised operation keeps the acc, its result comes a cycle later (ula)
    parameter bit NORM2 = 1'b0,
    parameter int SGN = 0,
    parameter int F_SGN = 0,
    parameter int NEG = 0,
    parameter int NEG_M = 0,
    parameter int F_NEG = 0,
    parameter int F_NEG_M = 0,
    parameter int ABS = 0,
    parameter int ABS_M = 0,
    parameter int F_ABS = 0,
    parameter int F_ABS_M = 0,
    parameter int PST = 0,
    parameter int PST_M = 0,
    parameter int F_PST = 0,
    parameter int F_PST_M = 0,
    parameter int NRM = 0,
    parameter int NRM_M = 0,
    parameter int I2F = 0,
    parameter int I2F_M = 0,
    parameter int F2I = 0,
    parameter int F2I_M = 0,
    parameter int AND = 0,
    parameter int ORR = 0,
    parameter int XOR = 0,
    parameter int INV = 0,
    parameter int INV_M = 0,
    parameter int LAN = 0,
    parameter int LOR = 0,
    parameter int LIN = 0,
    parameter int LIN_M = 0,
    parameter int LES = 0,
    parameter int F_LES = 0,
    parameter int GRE = 0,
    parameter int F_GRE = 0,
    parameter int EQU = 0,
    parameter int SHL = 0,
    parameter int SHR = 0,
    parameter int SRS = 0,
    parameter int F_ROT = 0,
    parameter int F_SU1 = 0,
    parameter int F_SU2 = 0,
    parameter int F_SCL = 0,
    parameter int XPO = 0,
    parameter int XPO_M = 0,
    parameter int MLH = 0  // the high word of a product (#241)
) (
    // operation index
    input  logic [       5:0] op,
    // outputs one of the inputs (in1 -> from memory, in2 -> from accumulator)
    input  logic [NUBITS-1:0] in1,
    input  logic [NUBITS-1:0] in2,
    // two-parameter arithmetic operations
    input  logic [NUBITS-1:0] add,
    input  logic [NUBITS-1:0] mlt,
    input  logic [NUBITS-1:0] mlh,       // the product's low and high words
    input  logic [NUBITS-1:0] div,
    input  logic [NUBITS-1:0] mod,       // int-only
    input  logic [NUBITS-1:0] sgn,
    input  logic [NUBITS-1:0] fsgn,
    // one-parameter arithmetic operations
    input  logic [NUBITS-1:0] neg,
    input  logic [NUBITS-1:0] negm,
    input  logic [NUBITS-1:0] fneg,
    input  logic [NUBITS-1:0] fnegm,
    input  logic [NUBITS-1:0] abs,
    input  logic [NUBITS-1:0] absm,
    input  logic [NUBITS-1:0] fabs,
    input  logic [NUBITS-1:0] fabsm,
    input  logic [NUBITS-1:0] pst,
    input  logic [NUBITS-1:0] pstm,
    input  logic [NUBITS-1:0] fpst,
    input  logic [NUBITS-1:0] fpstm,
    input  logic [NUBITS-1:0] nrm,
    input  logic [NUBITS-1:0] nrmm,      // int-only
    input  logic [NUBITS-1:0] f2i,
    input  logic [NUBITS-1:0] f2im,
    // two-parameter logical operations
    input  logic [NUBITS-1:0] ann,
    input  logic [NUBITS-1:0] orr,
    input  logic [NUBITS-1:0] cor,       // and, or, xor
    // one-parameter logical operations
    input  logic [NUBITS-1:0] inv,
    input  logic [NUBITS-1:0] invm,      // not
    // two-parameter conditional operations
    input  logic [NUBITS-1:0] lan,
    input  logic [NUBITS-1:0] lor,       // int-only
    // one-parameter conditional operations
    input  logic [NUBITS-1:0] lin,
    input  logic [NUBITS-1:0] linm,      // int-only
    // comparison operations
    input  logic [NUBITS-1:0] les,
    input  logic [NUBITS-1:0] fles,
    input  logic [NUBITS-1:0] gre,
    input  logic [NUBITS-1:0] fgre,
    input  logic [NUBITS-1:0] equ,       // works for int and float
    // bit-shift operations
    input  logic [NUBITS-1:0] shl,
    input  logic [NUBITS-1:0] shr,
    input  logic [NUBITS-1:0] srs,       // <<, >> and >>>
    // operations from the normalization circuit
    input  logic [NUBITS-1:0] smx,       // the normaliser's output
    // F_ROT, final: it does not go through the normaliser (#159)
    input  logic [NUBITS-1:0] frot,
    // special operations (exponent surgery)
    input  logic [NUBITS-1:0] fscl,
    input  logic [NUBITS-1:0] xpo,
    input  logic [NUBITS-1:0] xpom,      // F_SCL/SF_SCL, XPO, XPO_M
    // outputs: every operation, and the ones that do not go through the
    // normaliser only (JIZ reads it: the normaliser stays out of the jump);
    // and whether op goes through the normaliser
    output logic [NUBITS-1:0] out,
    output logic [NUBITS-1:0] out_fast,
    output logic              is_norm
);

    // One term per operation, OR-ed: a term is its input when op selects it, 0
    // otherwise, and an operation the program does not have builds no term (a
    // constant 0). No input is ever a don't care (docs/design/README.md). The
    // operations that go through the normaliser (smx) are not terms: a 2-input
    // mux after the OR picks smx for them, so out_fast is the OR alone.

    // the operations whose result goes through the normaliser (smx)
    assign is_norm = ((F_ADD != 0) & (op == 6'd3)) |  // F_ADD
        ((F_MLT != 0) & (op == 6'd5)) |  // F_MLT
        ((F_DIV != 0) & (op == 6'd7)) |  // F_DIV
        ((I2F != 0) & (op == 6'd25)) |  // I2F
        ((I2F_M != 0) & (op == 6'd26)) |  // I2F_M
        ((F_SU1 != 0) & (op == 6'd47)) |  // F_SU1
        ((F_SU2 != 0) & (op == 6'd48));  // F_SU2

    // op 52 starts an F_DIV and keeps the accumulator too: it only tells a
    // divider shared with DIV/MOD that the division is a float one (#113)
    wire keep = (op == 6'd0) | ((F_DIV != 0) & (op == 6'd52))  // NOP, F_DIV's start
    // #PIPELN option 2: the product of MLT goes out a cycle later
    | (MLT2 & (op == 6'd4))  // MLT
    | (MLT2 & (op == 6'd53))  // MLH, likewise
    // a normalised operation with #PIPELN option 4, likewise
    | (NORM2 & is_norm);
    // t0: NOP and every instruction that keeps the accumulator
    wire [NUBITS-1:0] t0 = (keep) ? in2 : '0;  // NOP
    wire [NUBITS-1:0] t1 = (op == 6'd1) ? in1 : '0;  //   LOD

    // one row per operation
    wire [NUBITS-1:0] t2 = (ADD == 0) ? '0 : (op == 6'd2) ? add : '0;  // ADD
    wire [NUBITS-1:0] t4 = (MLT == 0 || MLT2) ? '0 : (op == 6'd4) ? mlt : '0;  // MLT
    wire [NUBITS-1:0] t6 = (DIV == 0) ? '0 : (op == 6'd6) ? div : '0;  // DIV
    wire [NUBITS-1:0] t8 = (MOD == 0) ? '0 : (op == 6'd8) ? mod : '0;  // MOD
    wire [NUBITS-1:0] t9 = (SGN == 0) ? '0 : (op == 6'd9) ? sgn : '0;  // SGN
    wire [NUBITS-1:0] t10 = (F_SGN == 0) ? '0 : (op == 6'd10) ? fsgn : '0;  // F_SGN
    wire [NUBITS-1:0] t11 = (NEG == 0) ? '0 : (op == 6'd11) ? neg : '0;  // NEG
    wire [NUBITS-1:0] t12 = (NEG_M == 0) ? '0 : (op == 6'd12) ? negm : '0;  // NEG_M
    wire [NUBITS-1:0] t13 = (F_NEG == 0) ? '0 : (op == 6'd13) ? fneg : '0;  // F_NEG
    wire [NUBITS-1:0] t14 = (F_NEG_M == 0) ? '0 : (op == 6'd14) ? fnegm : '0;  // F_NEG_M
    wire [NUBITS-1:0] t15 = (ABS == 0) ? '0 : (op == 6'd15) ? abs : '0;  // ABS
    wire [NUBITS-1:0] t16 = (ABS_M == 0) ? '0 : (op == 6'd16) ? absm : '0;  // ABS_M
    wire [NUBITS-1:0] t17 = (F_ABS == 0) ? '0 : (op == 6'd17) ? fabs : '0;  // F_ABS
    wire [NUBITS-1:0] t18 = (F_ABS_M == 0) ? '0 : (op == 6'd18) ? fabsm : '0;  // F_ABS_M
    wire [NUBITS-1:0] t19 = (PST == 0) ? '0 : (op == 6'd19) ? pst : '0;  // PST
    wire [NUBITS-1:0] t20 = (PST_M == 0) ? '0 : (op == 6'd20) ? pstm : '0;  // PST_M
    wire [NUBITS-1:0] t21 = (F_PST == 0) ? '0 : (op == 6'd21) ? fpst : '0;  // F_PST
    wire [NUBITS-1:0] t22 = (F_PST_M == 0) ? '0 : (op == 6'd22) ? fpstm : '0;  // F_PST_M
    wire [NUBITS-1:0] t23 = (NRM == 0) ? '0 : (op == 6'd23) ? nrm : '0;  // NRM
    wire [NUBITS-1:0] t24 = (NRM_M == 0) ? '0 : (op == 6'd24) ? nrmm : '0;  // NRM_M
    wire [NUBITS-1:0] t27 = (F2I == 0) ? '0 : (op == 6'd27) ? f2i : '0;  // F2I
    wire [NUBITS-1:0] t28 = (F2I_M == 0) ? '0 : (op == 6'd28) ? f2im : '0;  // F2I_M
    wire [NUBITS-1:0] t29 = (AND == 0) ? '0 : (op == 6'd29) ? ann : '0;  // AND
    wire [NUBITS-1:0] t30 = (ORR == 0) ? '0 : (op == 6'd30) ? orr : '0;  // ORR
    wire [NUBITS-1:0] t31 = (XOR == 0) ? '0 : (op == 6'd31) ? cor : '0;  // XOR
    wire [NUBITS-1:0] t32 = (INV == 0) ? '0 : (op == 6'd32) ? inv : '0;  // INV
    wire [NUBITS-1:0] t33 = (INV_M == 0) ? '0 : (op == 6'd33) ? invm : '0;  // INV_M
    wire [NUBITS-1:0] t34 = (LAN == 0) ? '0 : (op == 6'd34) ? lan : '0;  // LAN
    wire [NUBITS-1:0] t35 = (LOR == 0) ? '0 : (op == 6'd35) ? lor : '0;  // LOR
    wire [NUBITS-1:0] t36 = (LIN == 0) ? '0 : (op == 6'd36) ? lin : '0;  // LIN
    wire [NUBITS-1:0] t37 = (LIN_M == 0) ? '0 : (op == 6'd37) ? linm : '0;  // LIN_M
    wire [NUBITS-1:0] t38 = (LES == 0) ? '0 : (op == 6'd38) ? les : '0;  // LES
    wire [NUBITS-1:0] t39 = (F_LES == 0) ? '0 : (op == 6'd39) ? fles : '0;  // F_LES
    wire [NUBITS-1:0] t40 = (GRE == 0) ? '0 : (op == 6'd40) ? gre : '0;  // GRE
    wire [NUBITS-1:0] t41 = (F_GRE == 0) ? '0 : (op == 6'd41) ? fgre : '0;  // F_GRE
    wire [NUBITS-1:0] t42 = (EQU == 0) ? '0 : (op == 6'd42) ? equ : '0;  // EQU
    wire [NUBITS-1:0] t43 = (SHL == 0) ? '0 : (op == 6'd43) ? shl : '0;  // SHL
    wire [NUBITS-1:0] t44 = (SHR == 0) ? '0 : (op == 6'd44) ? shr : '0;  // SHR
    wire [NUBITS-1:0] t45 = (SRS == 0) ? '0 : (op == 6'd45) ? srs : '0;  // SRS
    wire [NUBITS-1:0] t46 = (F_ROT == 0) ? '0 : (op == 6'd46) ? frot : '0;  // F_ROT
    wire [NUBITS-1:0] t49 = (F_SCL == 0) ? '0 : (op == 6'd49) ? fscl : '0;  // F_SCL
    wire [NUBITS-1:0] t50 = (XPO == 0) ? '0 : (op == 6'd50) ? xpo : '0;  // XPO
    wire [NUBITS-1:0] t51 = (XPO_M == 0) ? '0 : (op == 6'd51) ? xpom : '0;  // XPO_M
    wire [NUBITS-1:0] t53 = (MLH == 0 || MLT2) ? '0 : (op == 6'd53) ? mlh : '0;  // MLH

    assign out_fast = t0 | t1 | t2 | t4 | t6 | t8 | t9 | t10 | t11 | t12 | t13 | t14 | t15 |
                  t16 | t17 | t18 | t19 | t20 | t21 | t22 | t23 | t24 | t27 | t28 | t29 | t30 |
                  t31 | t32 | t33 | t34 | t35 | t36 | t37 | t38 | t39 | t40 | t41 | t42 | t43 |
                  t44 | t45 | t46 | t49 | t50 | t51 | t53;

    // the 2-input mux, only when the program has a normalised operation and not
    // #PIPELN option 4, where the normaliser's output joins a cycle later, in ula
    generate
        if ((F_ADD | F_MLT | F_DIV | I2F | I2F_M | F_SU1 | F_SU2) != 0 && !NORM2) begin : g_norm_out
            assign out = (is_norm) ? smx : out_fast;
        end else begin : g_norm_out
            assign out = out_fast;
        end
    endgenerate

endmodule

// ****************************************************************************
// Auxiliary circuits for floating-point operations ***************************
// ****************************************************************************

// equalizes the exponent of two numbers --------------------------------------
// for operations that require mantissas at the same order of magnitude. e.g., F_ADD

module ula_denorm #(
    parameter int MAN = 23,
    parameter int EXP = 8,
    // extra low bits kept below the mantissa (3 = guard/round/sticky, FROUND 2)
    parameter int G   = 0
) (
    input logic neg1,
    input logic neg2,  // invert the sign
    input logic [MAN+EXP:0] in1,
    input logic [MAN+EXP:0] in2,
    output logic signed [EXP-1 : 0] e_out,  // the larger exponent
    output logic s_big,
    output logic s_small,  // signs of the two operands, big/small order
    output logic [MAN+G-1:0] m_big,
    output logic [MAN+G-1:0] m_small  // aligned magnitudes: m_big as is, m_small shifted right
);

    localparam int W = MAN + G;  // mantissa + extra bits

    // unpack the registered inputs -----------------------------------------------

    wire                  s1_in = (neg1) ? ~in1[MAN+EXP] : in1[MAN+EXP];
    wire                  s2_in = (neg2) ? ~in2[MAN+EXP] : in2[MAN+EXP];
    wire signed [EXP-1:0] e1_in = in1[MAN+EXP-1:MAN];
    wire signed [EXP-1:0] e2_in = in2[MAN+EXP-1:MAN];
    wire        [MAN-1:0] m1_in = in1[MAN-1:0];
    wire        [MAN-1:0] m2_in = in2[MAN-1:0];

    // order the operands by exponent ---------------------------------------------
    // both differences are computed in parallel (no negation in series); the one
    // that is non-negative is the shift of the smaller operand

    wire signed [  EXP:0] d12 = e1_in - e2_in;
    wire signed [  EXP:0] d21 = e2_in - e1_in;

    wire                  swap = d12[EXP];  // e1 < e2
    wire        [  EXP:0] shift = (swap) ? d21 : d12;  // |e1 - e2|

    assign e_out   = (swap) ? e2_in : e1_in;
    assign s_big   = (swap) ? s2_in : s1_in;
    assign s_small = (swap) ? s1_in : s2_in;
    wire [MAN-1:0] mb_in = (swap) ? m2_in : m1_in;
    wire [MAN-1:0] ms_in = (swap) ? m1_in : m2_in;

    // right-shift the smaller mantissa (one shifter) -----------------------------

    // the mantissas are widened by G zero bits, so what the shift pushes out lands
    // in the extra bits instead of being lost (G = 0: plain shift)
    logic [W-1:0] mb_ext, ms_ext;
    wire [W-1:0] ms_sh = ms_ext >> shift;

    generate
        if (G != 0) begin : g_sticky
            assign mb_ext = {mb_in, {G{1'b0}}};
            assign ms_ext = {ms_in, {G{1'b0}}};
            // the lowest extra bit also collects every bit shifted past it (sticky)
            // bits below `shift` are the ones shifted out: select them with a thermometer
            // mask (a decoder, not a second shifter) and OR them
            wire [W-1:0] lost = ~({W{1'b1}} << shift);  // all ones when shift >= W
            wire         st = |(ms_ext & lost);
            assign m_small = {ms_sh[W-1:1], ms_sh[0] | st};
        end else begin : g_plain
            assign mb_ext  = mb_in;
            assign ms_ext  = ms_in;
            assign m_small = ms_sh;
        end
    endgenerate

    assign m_big = mb_ext;

endmodule

// leading-zero count of a W-bit word, by a tree -------------------------------
// Pads W to a power of two with ones below (they never add zeros above a
// one), then merges pairs over log2(W) levels: a pair's count is the left
// count when the left half has a one, else the left half's width plus the
// right count. A zero word counts W (the normaliser handles it apart).

module ula_lzc #(
    parameter int W  = 26,
    parameter int CW = 8    // width of the count
) (
    input  logic [W -1:0] in,
    output logic [CW-1:0] out
);

    localparam int L = $clog2(W);  // levels
    localparam int P = 1 << L;     // padded width

    logic [P-1:0] x;
    generate
        if (P > W) begin : g_pad
            assign x = {in, {(P - W) {1'b1}}};
        end else begin : g_pad
            assign x = in;
        end
    endgenerate

    // level k holds P>>k nodes, each a count of L+1 bits plus "all zero"
    genvar k, j;
    generate
        for (k = 0; k <= L; k++) begin : g_lv
            logic [(P>>k)*(L+1)-1:0] cnt;
            logic [(P>>k)      -1:0] zer;
            if (k == 0) begin : g_leaf
                for (j = 0; j < P; j++) begin : g_b
                    assign zer[j]              = ~x[j];
                    assign cnt[j*(L+1)+:(L+1)] = {{L{1'b0}}, ~x[j]};
                end
            end else begin : g_node
                for (j = 0; j < (P >> k); j++) begin : g_n
                    // left = the more significant child (index 2j+1)
                    wire       zl = g_lv[k-1].zer[2*j+1];
                    wire       zr = g_lv[k-1].zer[2*j];
                    wire [L:0] cl = g_lv[k-1].cnt[(2*j+1)*(L+1)+:(L+1)];
                    wire [L:0] cr = g_lv[k-1].cnt[(2*j)*(L+1)+:(L+1)];
                    assign zer[j] = zl & zr;
                    // the 1 at the count's width
                    assign cnt[j*(L+1)+:(L+1)] = (zl) ? (({{L{1'b0}}, 1'b1} << (k - 1)) + cr) : cl;
                end
            end
        end
    endgenerate

    wire [L:0] total = g_lv[L].cnt[L:0];
    assign out = total;  // zero-extended (or cut) to CW

endmodule

// normalization of a floating-point number -----------------------------------
// left-shift until the most significant bit of the mantissa is 1 -------------

// The operators hand in an exponent 2 bits wider than the format, so an
// overflow/underflow is still visible here. FROUND selects what to do with it:
//   0 - legacy: the exponent wraps modulo 2^EXP, zero keeps the sign the
//       operator hands in (F_ADD and F_MLT hand +0, F_DIV its operands' sign)
//   1 - saturate on overflow, flush to canonical zero on underflow (and on zero)
//   2 - as 1, plus round to nearest even on the G extra bits of the mantissa

module ula_norm #(
    parameter int MAN = 23,
    parameter int EXP = 8,
    parameter int FROUND = 0,
    parameter int G = 0,  // extra low bits carried by the mantissa (3 when FROUND = 2)
    // some instantiated operator needs the leading-zero count (F_ADD, I2F; F_MLT/F_DIV at level 0)
    parameter bit LZC = 1'b1,
    // some instantiated operator takes the direct path (F_MLT/F_DIV at FROUND >= 1)
    parameter bit DIR = 1'b0
) (
    input logic [MAN+EXP+G+2:0] in,  // {s, e[EXP+1:0], m[MAN+G-1:0]}: needs a leading-zero count
    input logic [MAN+EXP+G+2:0] in_d,  // same format, already aligned to its top bit
    input logic use_d,  // take in_d (skips the leading-zero count)
    output logic [MAN+EXP : 0] out
);

    localparam int W = MAN + G;

    // Only the paths some opcode of the program needs are built: a processor
    // that only multiplies at FROUND >= 1 carries no leading-zero counter, one
    // that only adds carries no direct path.

    logic                  sig;
    logic        [W-1 : 0] nrm;  // the LSB of the mantissa field keeps weight 2^e_nrm
    logic signed [EXP+1:0] e_nrm;
    logic                  zman;

    generate
        if (LZC) begin : g_lzc

            // leading-zero path ------------------------------------------------------

            wire                    sig_l = in[MAN+EXP+G+2];
            wire signed [EXP+1 : 0] exp_l = in[MAN+EXP+G+1:W];
            wire        [  W-1 : 0] man_l = in[W-1:0];

            // the shift is the leading-zero count. It passes W-1 only for a zero
            // mantissa (it counts W), and then the result does not read it: the
            // shifted mantissa is 0 for any shift, and zman puts the zero exponent
            // at level 0 and the canonical zero at levels 1 and 2. The cap that held
            // it at W-1 sat between the count and the shift, on the float add's
            // path, and changed nothing (#163)
            logic       [  EXP-1:0] lz;
            ula_lzc #(
                .W (W),
                .CW(EXP)
            ) lzc (
                .in (man_l),
                .out(lz)
            );

            wire        [EXP-1:0] sh = lz;
            wire        [W-1 : 0] nrm_l = man_l << sh;
            wire signed [EXP+1:0] e_l = exp_l - {{2{1'b0}}, sh};

            if (DIR) begin : g_both
                // direct path (no shift) beside it, selected per opcode
                assign sig   = (use_d) ? in_d[MAN+EXP+G+2] : sig_l;
                assign nrm   = (use_d) ? in_d[W-1:0] : nrm_l;
                assign e_nrm = (use_d) ? $signed(in_d[MAN+EXP+G+1:W]) : e_l;
                assign zman  = (use_d) ? (in_d[W-1:0] == '0) : (man_l == '0);
            end else begin : g_only
                assign sig   = sig_l;
                assign nrm   = nrm_l;
                assign e_nrm = e_l;
                assign zman  = (man_l == '0);
            end

        end else begin : g_direct

            // direct path only: every normalized operator of this program arrives aligned
            assign sig   = in_d[MAN+EXP+G+2];
            assign nrm   = in_d[W-1:0];
            assign e_nrm = $signed(in_d[MAN+EXP+G+1:W]);
            assign zman  = (in_d[W-1:0] == '0);

        end
    endgenerate

    // as bit patterns of their own width (a 32-bit integer expression made the
    // synthesizers warn of truncation): 2^(EXP-1) - 1 and -2^(EXP-1)
    localparam logic signed [EXP+1:0] EMAX = {3'b000, {(EXP - 1) {1'b1}}};  // largest exponent
    localparam logic signed [EXP+1:0] EZERO = {
        3'b111, {(EXP - 1) {1'b0}}
    };  // exponent of the zero encoding

    logic                  out_s;
    logic signed [EXP-1:0] out_e;
    logic        [MAN-1:0] out_m;

    generate
        if (FROUND == 0) begin : g_legacy
            // exponent wraps modulo 2^EXP, zero keeps the operand sign
            assign out_s = sig;
            assign out_e = (zman) ? EZERO[EXP-1:0] : e_nrm[EXP-1:0];
            assign out_m = nrm[W-1:G];
        end else begin : g_ranged
            // round to nearest even on the extra bits (nothing to do when G = 0)
            wire  [MAN-1:0] mnt = nrm[W-1:G];
            logic           inc;
            if (G != 0) begin : g_rne
                wire grd = nrm[G-1];  // first bit below the mantissa
                wire stk = |nrm[G-2:0];  // anything below it
                assign inc = grd & (stk | mnt[0]);
            end else begin : g_trunc
                assign inc = 1'b0;
            end
            wire [MAN : 0] rnd = {1'b0, mnt} + {{MAN{1'b0}}, inc};
            wire rc = rnd[MAN];  // carry out: mantissa was all ones
            wire [MAN-1:0] m_rnd = (rc) ? {1'b1, {MAN - 1{1'b0}}} : rnd[MAN-1:0];
            // exponent and range check for both outcomes of the rounding carry, in
            // parallel with the increment; the carry only picks at the end (carry-select)
            wire signed [EXP+1:0] e_r0 = e_nrm;
            wire signed [EXP+1:0] e_r1 = e_nrm + {{EXP + 1{1'b0}}, 1'b1};
            wire zero0 = zman | (e_r0 < EZERO);
            wire zero1 = zman | (e_r1 < EZERO);
            wire ovf0 = (e_r0 > EMAX);
            wire ovf1 = (e_r1 > EMAX);
            wire signed [EXP+1:0] e_rnd = (rc) ? e_r1 : e_r0;
            wire zero = (rc) ? zero1 : zero0;  // canonical zero on a zero or underflowed result
            wire ovf = (rc) ? ovf1 : ovf0;  // saturate on overflow
            assign out_s = (zero) ? 1'b0 : sig;
            assign out_e = (zero) ? EZERO[EXP-1:0] : (ovf) ? EMAX[EXP-1:0] : e_rnd[EXP-1:0];
            assign out_m = (zero) ? '0 : (ovf) ? {MAN{1'b1}} : m_rnd;
        end
    endgenerate

    assign out = {out_s, out_e, out_m};

endmodule

// multiplexer of operations that require normalization -----------------------

module norm_mux #(
    parameter int NUBITS = 32,
    parameter int NBMANT = 23,
    parameter int NBEXPO = 8,
    parameter int FROUND = 0,
    parameter int G = 0,
    parameter bit LZC = 1'b1,  // see ula_norm
    parameter bit DIR = 1'b0,
    // the normalised operations the program has: an input is built into the
    // muxes only when its operation is there
    parameter int F_ADD = 0,
    parameter int F_SU1 = 0,
    parameter int F_SU2 = 0,
    parameter int F_MLT = 0,
    parameter int F_DIV = 0,
    parameter int I2F = 0,
    parameter int I2F_M = 0,
    parameter bit I2fD = 1'b0,  // 1: I2F arrives aligned and takes the direct path (#155)
    // #PIPELN option 4: the normaliser's inputs registered, its output a cycle later
    parameter bit REG = 1'b0
) (
    input logic clk,
    input logic ce,
    input logic [5:0] op,
    // operator outputs carry a 2-bit-wider exponent and G extra mantissa bits
    input logic [NUBITS+G+1:0] fadd,
    input logic [NUBITS+G+1:0] fmlt,
    input logic [NUBITS+G+1:0] fdiv,
    input logic [NUBITS+G+1:0] i2f,
    input logic [NUBITS+G+1:0] i2fm,
    output logic [NUBITS  -1:0] out
);

    // Both muxes as in ula_mux: one term per operation, OR-ed, built only when
    // the program has the operation (no don't-care input, docs/design/README.md).
    localparam int W2 = NUBITS + G + 2;

    // operands that need the leading-zero count (F_MLT/F_DIV too at level 0, where
    // the legacy path is kept bit for bit). At levels 1 and 2 F_MLT and F_DIV
    // always take the direct path (use_d below), so their legs here exist only at
    // level 0: they sat in front of the count, on the float add's critical path,
    // read by nothing (#158)
    // one row per operation
    wire [W2-1:0] l3 = (F_ADD == 0) ? '0 : (op == 6'd3) ? fadd : '0;  // F_ADD
    wire [W2-1:0] l5 = (F_MLT == 0 || FROUND != 0) ? '0 : (op == 6'd5) ? fmlt : '0;  // F_MLT
    wire [W2-1:0] l7 = (F_DIV == 0 || FROUND != 0) ? '0 : (op == 6'd7) ? fdiv : '0;  // F_DIV
    wire [W2-1:0] l25 = (I2F == 0 || I2fD) ? '0 : (op == 6'd25) ? i2f : '0;  // I2F
    wire [W2-1:0] l26 = (I2F_M == 0 || I2fD) ? '0 : (op == 6'd26) ? i2fm : '0;  // I2F_M
    // F_SU1 and F_SU2 run on the addition circuit
    wire [W2-1:0] l47 = (F_SU1 == 0) ? '0 : (op == 6'd47) ? fadd : '0;  // F_SU1
    wire [W2-1:0] l48 = (F_SU2 == 0) ? '0 : (op == 6'd48) ? fadd : '0;  // F_SU2

    wire [W2-1:0] imux_l = l3 | l5 | l7 | l25 | l26 | l47 | l48;

    // operands already aligned to their top bit by the operator (FROUND >= 1):
    // they skip the leading-zero count and go straight to rounding/saturation.
    // I2F too with I2fD, which the ALU sets when no add needs the count (#155)
    wire use_d = (FROUND != 0) & ((op == 6'd5) | (op == 6'd7) |  // F_MLT, F_DIV
    (I2fD & ((op == 6'd25) | (op == 6'd26))));  // I2F, I2F_M

    // one row per operation
    wire [W2-1:0] d5 = (F_MLT == 0) ? '0 : (op == 6'd5) ? fmlt : '0;  // F_MLT
    wire [W2-1:0] d7 = (F_DIV == 0) ? '0 : (op == 6'd7) ? fdiv : '0;  // F_DIV
    wire [W2-1:0] d25 = (I2F == 0 || !I2fD) ? '0 : (op == 6'd25) ? i2f : '0;  // I2F
    wire [W2-1:0] d26 = (I2F_M == 0 || !I2fD) ? '0 : (op == 6'd26) ? i2fm : '0;  // I2F_M

    wire [W2-1:0] imux_d = d5 | d7 | d25 | d26;

    // perform the normalization; with #PIPELN option 4 on the inputs of the cycle before
    // (#240): the register cuts memory -> operator -> normaliser -> acc in two
    logic [W2-1:0] n_l, n_d;
    logic n_use;
    generate
        if (REG) begin : g_reg_in
            logic [W2-1:0] r_l, r_d;
            logic r_use;
            always_ff @(posedge clk)
                if (ce) begin
                    r_l   <= imux_l;
                    r_d   <= imux_d;
                    r_use <= use_d;
                end
            assign n_l   = r_l;
            assign n_d   = r_d;
            assign n_use = r_use;
        end else begin : g_reg_in
            assign n_l   = imux_l;
            assign n_d   = imux_d;
            assign n_use = use_d;
        end
    endgenerate
    ula_norm #(
        .MAN(NBMANT),
        .EXP(NBEXPO),
        .FROUND(FROUND),
        .G(G),
        .LZC(LZC),
        .DIR(DIR)
    ) ula_norm (
        .in(n_l),
        .in_d(n_d),
        .use_d(n_use),
        .out(out)
    );

endmodule

// ****************************************************************************
// Two-parameter arithmetic operations ****************************************
// ****************************************************************************

// ADD - fixed-point addition -------------------------------------------------

module ula_add #(
    parameter int NUBITS = 32
) (
    input  logic signed [NUBITS-1:0] in1,
    input  logic signed [NUBITS-1:0] in2,
    output logic signed [NUBITS-1:0] out
);

    assign out = in1 + in2;

endmodule

// F_ADD - floating-point addition --------------------------------------------

module ula_fadd #(
    parameter int MAN    = 23,
    parameter int EXP    = 8,
    parameter int FROUND = 0,
    parameter int G      = 0
) (
    input  logic signed [    EXP-1 : 0] e_in,
    input  logic                        s_big,
    input  logic                        s_small,  // operand signs (big = larger exponent)
    input  logic        [  MAN+G-1 : 0] m_big,
    input  logic        [  MAN+G-1 : 0] m_small,  // aligned magnitudes
    output logic        [MAN+EXP+G+2:0] out       // exponent 2 bits wider (see ula_norm)
);

    localparam int W = MAN + G;

    // sign-magnitude addition: equal signs add the magnitudes; different signs
    // subtract both ways in parallel and keep the non-negative difference (the
    // borrow of big-small says which). One adder delay instead of three (the
    // two's-complement conversions of the operands and of the result).
    wire same = (s_big == s_small);
    wire [W:0] sum = {1'b0, m_big} + {1'b0, m_small};
    wire [W:0] dbs = {1'b0, m_big} - {1'b0, m_small};
    wire [W:0] dsb = {1'b0, m_small} - {1'b0, m_big};
    wire bneg = dbs[W];  // m_big < m_small
    wire [W:0] m = (same) ? sum : (bneg) ? dsb : dbs;  // magnitude of the result (carry in bit W)
    wire nz = |m;
    wire s_out = nz & ((same) ? s_big : (bneg) ? s_small : s_big);  // an exact zero is +0
    wire carry = m[W];  // the sum outgrew the mantissa

    wire signed [EXP+1:0] e_wide = {{2{e_in[EXP-1]}}, e_in};
    logic signed [EXP+1:0] e_out;
    logic [W-1 : 0] m_out;

    generate
        if (FROUND == 0) begin : g_legacy
            // always shift right by one: the LSB is lost even when there was no carry
            assign e_out = e_wide + {{EXP + 1{1'b0}}, 1'b1};
            assign m_out = m[W:1];
        end else if (G == 0) begin : g_keep_lsb
            // shift (and bump the exponent) only when the sum actually carried out
            assign e_out = e_wide + {{EXP + 1{1'b0}}, carry};
            assign m_out = (carry) ? m[W:1] : m[W-1:0];
        end else begin : g_keep_lsb_sticky
            // same, folding the bit that falls off the shift into the sticky bit
            assign e_out = e_wide + {{EXP + 1{1'b0}}, carry};
            assign m_out = (carry) ? {m[W:2], m[1] | m[0]} : m[W-1:0];
        end
    endgenerate

    assign out = {s_out, e_out, m_out};

endmodule

// MLT - fixed-point multiplication -------------------------------------------

module ula_mlt #(
    parameter int NUBITS = 32,
    // #PIPELN option 2: the operands registered, the product a cycle later
    parameter bit REG = 1'b0,
    parameter bit HI = 1'b0  // MLH (#241): the full 2*NUBITS-bit product, its high word out too
) (
    input logic signed [NUBITS-1:0] in1,
    input logic signed [NUBITS-1:0] in2,
    output logic signed [NUBITS-1:0] out,  // the low word (MLT)
    input logic clk,
    input logic ce,
    output logic signed [NUBITS-1:0] hi  // the high word (MLH)
);

    logic signed [NUBITS-1:0] a, b;
    generate
        if (REG) begin : g_reg_in
            logic signed [NUBITS-1:0] a_r, b_r;
            always_ff @(posedge clk)
                if (ce) begin
                    a_r <= in1;
                    b_r <= in2;
                end
            assign a = a_r;
            assign b = b_r;
        end else begin : g_reg_in
            assign a = in1;
            assign b = in2;
        end
    endgenerate

    // without MLH only the low word is built, as wide as the operands: a full
    // product takes more of the FPGA's multiplier blocks
    generate
        if (HI) begin : g_full
            wire signed [2*NUBITS-1:0] p = a * b;
            assign out = p[NUBITS-1:0];
            assign hi  = p[2*NUBITS-1:NUBITS];
        end else begin : g_full
            assign out = a * b;
            assign hi  = '0;
        end
    endgenerate

endmodule

// F_MLT - floating-point multiplication --------------------------------------

module ula_fmlt #(
    parameter int MAN    = 23,
    parameter int EXP    = 8,
    parameter int FROUND = 0,
    parameter int G      = 0
) (
    input  logic [  MAN+EXP : 0] in1,
    input  logic [  MAN+EXP : 0] in2,
    output logic [MAN+EXP+G+2:0] out   // exponent 2 bits wider (see ula_norm)
);

    localparam int W = MAN + G;
    localparam logic signed [EXP+1:0] EZERO = {
        3'b111, {(EXP - 1) {1'b0}}
    };  // -2^(EXP-1), at its own width

    // separate the parts of the input signals ------------------------------------

    wire                     s1 = in1[MAN+EXP];
    wire                     s2 = in2[MAN+EXP];
    wire signed  [  EXP+1:0] e1 = {{2{in1[MAN+EXP-1]}}, in1[MAN+EXP-1:MAN]};
    wire signed  [  EXP+1:0] e2 = {{2{in2[MAN+EXP-1]}}, in2[MAN+EXP-1:MAN]};
    wire         [  MAN-1:0] m1 = in1[MAN-1:0];
    wire         [  MAN-1:0] m2 = in2[MAN-1:0];

    // compute the sign -----------------------------------------------------------

    wire                     s_mlt = (s1 != s2);

    // compute the mantissa value -------------------------------------------------

    wire         [2*MAN-1:0] mult = m1 * m2;
    wire                     top = mult[2*MAN-1];  // does the product occupy the top bit?

    // compute the exponent value (for a product that occupies the top bit) -------

    wire signed  [  EXP+1:0] e_top = e1 + e2 + MAN[EXP+1:0];

    // finalize -------------------------------------------------------------------

    logic                    s_out;
    logic signed [  EXP+1:0] e_out;
    logic        [  W-1 : 0] m_out;

    generate
        if (FROUND == 0) begin : g_legacy
            // top MAN bits of the product; a zero product is encoded here directly
            wire [MAN-1:0] m_top = mult[2*MAN-1:MAN];
            wire           nz = (m_top != '0);
            assign s_out = (nz) ? s_mlt : 1'b0;
            assign e_out = (nz) ? e_top : EZERO;
            assign m_out = m_top;
        end else if (G == 0) begin : g_keep_lsb
            // when the top bit is 0 take the slice one bit lower (and the exponent one less)
            assign s_out = s_mlt;
            assign e_out = e_top - {{EXP + 1{1'b0}}, ~top};
            assign m_out = (top) ? mult[2*MAN-1:MAN] : mult[2*MAN-2:MAN-1];
        end else if (G == 3) begin : g_keep_lsb_sticky
            // same, with two more product bits and the OR of the rest as sticky; the
            // slices are written for G = 3, so any other G stops the elaboration (#185)
            assign s_out = s_mlt;
            assign e_out = e_top - {{EXP + 1{1'b0}}, ~top};
            assign m_out = (top) ? {mult[2*MAN-1:MAN-2], |mult[MAN-3:0]} :
                                   {mult[2*MAN-2:MAN-3], |mult[MAN-4:0]};
        end else begin : g_check
            ula_fmlt_G_must_be_0_or_3 g_rule ();
        end
    endgenerate

    assign out = {s_out, e_out, m_out};

endmodule

// dividers -------------------------------------------------------------------
// DIV, MOD and F_DIV are the longest paths of the processor (~5x the base's,
// docs/design/pipeln-and-division.md). Each divider is a restoring array cut by
// registers into STG parts of about the same delay (ula_idiv 5, ula_fdiv 4), so
// it takes STG cycles and every other path keeps its one: the compilers write
// each division as `<div> x`, STG-2 slots and `<read>` (Compilers/common
// asm_divseq, ASM_DIV_WORDS_*), and the last word, QUO / REM / F_QUO, finds
// the result at the end of the array. The division itself keeps the
// accumulator (ALU operation 0, or 52 for F_DIV), so a slot may hold an
// instruction that leaves something outside it, a SET or a PSH (asm_divslot,
// #113); the others are NOPs. A program with both an integer division and F_DIV has one array
// for the two (ula_div_sh, #151), and its F_DIV takes the integer's 5 cycles. Nothing waits: the
// cuts carry with the data everything the later parts need, so the inputs may
// change every cycle.

// restoring divider array ----------------------------------------------------
// One row per quotient bit: the partial remainder shifts left taking the next
// dividend bit, the divisor is subtracted, and the row keeps the difference
// when there is no borrow (quotient bit 1). The remainder entering the array
// (r0) and the one leaving it (rem) are below the divisor d.
//
// The rows split into STG groups with a register in front of each group but
// the first: the remainder, the quotient bits found so far, the divisor, the
// dividend bits and `side` (what the caller needs at the end, computed from
// the inputs of the first cycle) travel together, one group a cycle; q, rem
// and side_o are the inputs' of STG-1 cycles before. PRE10/POST10 are the
// logic in the same register-to-register path before the array (data memory
// read, operand select, magnitudes) and after it (slice, sign, normaliser,
// ALU output mux, jump decision, PC), in tenths of a row: the first and last
// groups are shorter, they share their cycle with it.

module div_array #(
    parameter int N      = 23,  // divisor bits
    parameter int R      = 24,  // rows = quotient bits
    parameter int S      = 1,   // side bits
    parameter int STG    = 3,   // cycles it takes
    parameter int PRE10  = 8,
    parameter int POST10 = 36
) (
    input  logic [N : 0] r0,      // remainder entering row 0 (< d)
    input  logic [R-1:0] nb,      // dividend bit each row takes, nb[R-1] in row 0
    input  logic [N-1:0] d,       // divisor
    input  logic [S-1:0] side,    // carried along, untouched
    output logic [R-1:0] q,       // quotient, q[R-1] from row 0
    output logic [N : 0] rem,     // final remainder (< d)
    output logic [S-1:0] side_o,
    input  logic         clk,
    input  logic         ce
);

    // the first row of group s (group 0 starts at row 0), chosen so that every
    // cycle carries the same logic, the outside logic included: with PRE + R rows
    // + POST in all, group s starts where s/STG of it is behind,
    // round(s*(PRE+R+POST)/STG - PRE) rows into the array (kept within it and one
    // row apart); and the group a row falls in
    function automatic int first_row(input int s);
        int b10, b;
        b10 = (s * (PRE10 + 10 * R + POST10)) / STG - PRE10;  // tenths of a row
        b   = (b10 + 5) / 10;
        if (b < s) b = s;  // at least one row a group
        if (b > R - (STG - s)) b = R - (STG - s);
        first_row = (s <= 0) ? 0 : b;
    endfunction

    function automatic int group_of(input int row);
        group_of = 0;
        for (int i = 1; i < STG; i++) if (row >= first_row(i)) group_of = i;
    endfunction

    logic [N : 0] rp[R+1];  // partial remainders (< d after each row)
    logic [N : 0] rin[R];  // the remainder each row starts from
    logic [N-1:0] dv[R];  // the divisor each row subtracts
    logic [R-1:0] nbv;  // the dividend bits the rows take
    logic [R-1:0] qc;  // quotient bits as each row computes them

    assign rp[0] = r0;

    genvar r, s;
    generate
        for (r = 0; r < R; r++) begin : g_row
            wire [N+1:0] shr = {rin[r], nbv[R-1-r]};  // remainder << 1 | bit
            wire [N+1:0] dif = shr - {2'b00, dv[r]};

            assign qc[R-1-r] = ~dif[N+1];  // no borrow: the divisor fits
            assign rp[r+1]   = (qc[R-1-r]) ? dif[N:0] : shr[N:0];
        end

        for (s = 1; s < STG; s++) begin : g_cut  // the register in front of group s
            localparam int B  = first_row(s);      // its first row
            localparam int BP = first_row(s - 1);  // the previous group's first row
            logic [N : 0] rreg = '0;  // the remainder entering row B
            logic [R-1:0] qreg = '0;  // quotient bits of rows [0, B)
            logic [N-1:0] dreg = '0;  // the divisor
            logic [R-1:0] nbreg = '0;  // the dividend bits
            logic [S-1:0] sreg = '0;  // side
            logic [R-1:0] qprev;
            logic [N-1:0] dprev;
            logic [R-1:0] nbprev;
            logic [S-1:0] sprev;
            if (s == 1) begin : g_first
                assign qprev  = '0;
                assign dprev  = d;
                assign nbprev = nb;
                assign sprev  = side;
            end else begin : g_later
                assign qprev  = g_cut[s-1].qreg;
                assign dprev  = g_cut[s-1].dreg;
                assign nbprev = g_cut[s-1].nbreg;
                assign sprev  = g_cut[s-1].sreg;
            end
            always_ff @(posedge clk)
                if (ce) begin
                    rreg  <= rp[B];
                    dreg  <= dprev;
                    nbreg <= nbprev;
                    sreg  <= sprev;
                    for (int k = 0; k < R; k++)  // rows [BP, B) from this group, [0, BP) carried
                    qreg[R-1-k] <= (k < BP) ? qprev[R-1-k] : (k < B) ? qc[R-1-k] : 1'b0;
                end
        end

        for (r = 0; r < R; r++) begin : g_link
            localparam int GR = group_of(r);
            if (GR > 0 && r == first_row(GR)) begin : g_starts
                assign rin[r] = g_cut[GR].rreg;
            end else begin : g_plain
                assign rin[r] = rp[r];
            end
            if (GR > 0) begin : g_late_op
                assign dv[r]      = g_cut[GR].dreg;
                assign nbv[R-1-r] = g_cut[GR].nbreg[R-1-r];
            end else begin : g_early_op
                assign dv[r]      = d;
                assign nbv[R-1-r] = nb[R-1-r];
            end
        end

        if (STG > 1) begin : g_out_late
            for (r = 0; r < R; r++) begin : g_qsel
                if (r < first_row(STG - 1)) begin : g_early
                    assign q[R-1-r] = g_cut[STG-1].qreg[R-1-r];
                end else begin : g_late
                    assign q[R-1-r] = qc[R-1-r];
                end
            end
            assign side_o = g_cut[STG-1].sreg;
        end else begin : g_out_now
            assign q      = qc;
            assign side_o = side;
        end
    endgenerate

    assign rem = rp[R];

endmodule

// DIV / MOD - fixed-point division and remainder -----------------------------
// One array for both: the quotient comes out of the rows, the remainder is
// what the last one leaves; the ALU's operation (the last word: QUO or REM)
// picks which. Truncating signed division (C, Verilog) from the magnitudes:
// the quotient is negative when the signs differ, the remainder takes the
// dividend's sign. INT_MIN / -1, the one quotient that does not fit, wraps
// to INT_MIN by itself (|INT_MIN| / 1 negated in NUBITS bits), which is what
// Verilog defines and what both simulators now agree on. A zero
// divisor: every row finds that it fits, an all-ones quotient that the sign
// correction leaves -1 (dividend >= 0) or makes 1 (dividend < 0), and the
// dividend as the remainder; the manual defines it so (issue #34).
// (*) Re-measured after #157 put pick_rem before the one negator (#193):
// cmm_cov_acc (DIV and MOD), Cyclone V 5CSEMA5F31C6, Quartus 23.1, seed 1,
// 2026-11-09, worst slack of each group at a 10 ns clock: -14.17, -14.10,
// -13.32, -14.00 ns, and -10.82 for the last one, which carries POST. POST10
// is not short: the last group has about a row (3.3 ns) to spare. One seed;
// moving a row into it is left to a fit across seeds.

module ula_idiv #(
    parameter int NUBITS = 32,
    parameter int PRE10  = 15,  // see div_array: the magnitudes count here
    parameter int POST10 = 28,  //   and the sign correction there (*)
    parameter int STG    = 5,   // cycles (Compilers/common ASM_DIV_WORDS_INT)
    parameter bit BOTH   = 1'b0    // 1: the program reads both (DIV and MOD)
) (
    input logic signed [NUBITS-1:0] in1,
    input logic signed [NUBITS-1:0] in2,  // in1 / in2, in1 % in2
    output logic signed [NUBITS-1:0] quo,
    output logic signed [NUBITS-1:0] rem,
    input logic clk,
    input logic ce,
    input logic pick_rem  // BOTH: this cycle reads the remainder (REM)
);

    wire  [NUBITS-1:0] a = in1[NUBITS-1] ? -in1 : in1;
    wire  [NUBITS-1:0] b = in2[NUBITS-1] ? -in2 : in2;
    logic [NUBITS-1:0] q;
    logic [NUBITS : 0] r;
    logic [       1:0] sg;  // {quotient negative, remainder negative}

    div_array #(
        .N(NUBITS),
        .R(NUBITS),
        .S(2),
        .STG(STG),
        .PRE10(PRE10),
        .POST10(POST10)
    ) arr (
        .r0({(NUBITS + 1) {1'b0}}),
        .nb(a),
        .d(b),
        .side({in1[NUBITS-1] ^ in2[NUBITS-1], in1[NUBITS-1]}),
        .q(q),
        .rem(r),
        .side_o(sg),
        .clk(clk),
        .ce(ce)
    );

    idiv_out #(
        .NUBITS(NUBITS),
        .BOTH  (BOTH)
    ) outs (
        .q(q),
        .r(r[NUBITS-1:0]),
        .sg(sg),
        .pick_rem(pick_rem),
        .quo(quo),
        .rem(rem)
    );

endmodule

// the signed results of the integer array: the quotient and the remainder from
// their magnitudes. The ALU reads one result per cycle, the quotient (QUO) or
// the remainder (REM). With both in the program (BOTH), the magnitude and its
// sign are picked first and negated once, one negator instead of two (#157);
// with one, the other output is unread and synthesis drops it. tb_alu, which
// checks both at once, uses BOTH = 0.

module idiv_out #(
    parameter int NUBITS = 32,
    parameter bit BOTH   = 1'b0
) (
    input  logic        [NUBITS-1:0] q,
    input  logic        [NUBITS-1:0] r,         // the magnitudes
    input  logic        [       1:0] sg,        // {quotient negative, remainder negative}
    input  logic                     pick_rem,
    output logic signed [NUBITS-1:0] quo,
    output logic signed [NUBITS-1:0] rem
);

    generate
        if (BOTH) begin : g_one_neg
            wire [NUBITS-1:0] mag = (pick_rem) ? r : q;
            wire              ng = (pick_rem) ? sg[0] : sg[1];
            wire [NUBITS-1:0] res = (ng) ? -mag : mag;
            assign quo = res;
            assign rem = res;
        end else begin : g_two_neg
            assign quo = sg[1] ? -q : q;
            assign rem = sg[0] ? -r : r;
        end
    endgenerate

endmodule

// F_DIV - floating-point division --------------------------------------------

module ula_fdiv #(
    parameter int MAN    = 23,
    parameter int EXP    = 8,
    parameter int FROUND = 0,
    parameter int G      = 0,
    // the logic in the same register-to-register path outside the array, in
    // tenths of an array row: before it (data memory read, operand select) and
    // after it (slice, normaliser, ALU output mux, jump decision, PC). Measured
    // on the Cyclone V (2026-10-04): ~2.6 ns and ~11.3 ns against ~3.1 ns a row.
    parameter int PRE10  = 8,
    parameter int POST10 = 36,
    parameter int STG    = 4    // cycles (Compilers/common ASM_DIV_WORDS_FLT)
) (
    input logic [MAN+EXP : 0] in1,
    input logic [MAN+EXP : 0] in2,
    output logic [MAN+EXP+G+2:0] out,  // exponent 2 bits wider (see ula_norm)
    input logic clk,
    input logic ce
);


    wire                  s1 = in1[MAN+EXP];
    wire                  s2 = in2[MAN+EXP];
    wire signed [EXP+1:0] e1 = {{2{in1[MAN+EXP-1]}}, in1[MAN+EXP-1:MAN]};
    wire signed [EXP+1:0] e2 = {{2{in2[MAN+EXP-1]}}, in2[MAN+EXP-1:MAN]};
    wire        [MAN-1:0] m1 = in1[MAN-1:0];
    wire        [MAN-1:0] m2 = in2[MAN-1:0];

    // restoring divider array ----------------------------------------------------
    // Quotient of the dividend m1 << K by m2, one row per quotient bit. The `/`
    // operator would build a row per dividend bit (2*MAN of them); with a
    // normalized divisor (m2 >= 2^(MAN-1)) the quotient has only K+1 bits, so the
    // array keeps K+1 rows: the top MAN-1 dividend bits go straight into the
    // first partial remainder (they are already below the divisor). The final
    // partial remainder is the division's remainder: nonzero means the quotient
    // was truncated, which is exactly the sticky bit level 2 needs.
    //   level 0:  K = MAN-1    -> MAN   quotient bits (the legacy slice)
    //   level 1:  K = MAN      -> MAN+1 bits, the top one says where the slice is
    //   level 2:  K = MAN+G-1  -> MAN+G bits: mantissa, guard, round (+ sticky from the remainder)

    localparam int K = (FROUND == 0) ? MAN - 1 : (G == 0) ? MAN : MAN + G - 1;
    localparam int R = K + 1;  // quotient bits = rows

    // what the slice needs from the operands travels with the array: the sign,
    // the exponent difference, and whether the divisor is zero
    wire                  s_in = (s1 != s2);
    wire signed [EXP+1:0] e_in = e1 - e2 - MAN[EXP+1:0];
    wire                  dz_in = (m2 == '0);

    logic       [  R-1:0] q;  // quotient bits
    logic       [  MAN:0] rem;  // final remainder
    logic       [EXP+3:0] side;

    // the top MAN-1 dividend bits enter as the first remainder, m1[0] in row 0,
    // zeros below it
    div_array #(
        .N(MAN),
        .R(R),
        .S(EXP + 4),
        .STG(STG),
        .PRE10(PRE10),
        .POST10(POST10)
    ) arr (
        .r0({2'b00, m1[MAN-1:1]}),
        .nb({m1[0], {(R - 1) {1'b0}}}),
        .d(m2),
        .side({s_in, e_in, dz_in}),
        .q(q),
        .rem(rem),
        .side_o(side),
        .clk(clk),
        .ce(ce)
    );

    fdiv_slice #(
        .MAN(MAN),
        .EXP(EXP),
        .FROUND(FROUND),
        .G(G)
    ) slice (
        .q(q),
        .stk(|rem),
        .side(side),
        .out(out)
    );  // the sticky: remainder != 0

endmodule

// the float result from the quotient bits of the mantissas, the sticky (the
// remainder is not zero) and what travelled with them (sign, exponent
// difference, zero divisor) -------------------------------------------------

module fdiv_slice #(
    parameter int MAN    = 23,
    parameter int EXP    = 8,
    parameter int FROUND = 0,
    parameter int G      = 0
) (
    input logic [((FROUND == 0) ? MAN-1 : (G == 0) ? MAN : MAN+G-1):0] q,  // the K+1 quotient bits
    input logic stk,
    input logic [EXP+3 : 0] side,  // {sign, exponent difference, zero divisor}
    output logic [MAN+EXP+G+2:0] out
);

    localparam int W = MAN + G;
    localparam int K = (FROUND == 0) ? MAN - 1 : (G == 0) ? MAN : MAN + G - 1;
    localparam int R = K + 1;

    wire                   s_out = side[EXP+3];
    wire signed  [EXP+1:0] e_dif = side[EXP+2:1];
    wire                   dz = side[0];

    logic signed [EXP+1:0] e_out;
    logic        [W-1 : 0] m_out;

    generate
        if (FROUND == 0) begin : g_legacy
            // MAN quotient bits; when m1 < m2 the top one is 0 and the LSB is lost
            assign e_out = e_dif + {{EXP + 1{1'b0}}, 1'b1};
            assign m_out = q[MAN-1:0];
        end else begin : g_ranged
            wire                  top = q[R-1];  // quotient occupies its top bit
            wire signed [EXP+1:0] e_q = e_dif + {{EXP + 1{1'b0}}, top};
            logic       [W-1 : 0] m_q;
            if (G == 0) begin : g_keep_lsb
                assign m_q = (top) ? q[MAN:1] : q[MAN-1:0];
            end else begin : g_keep_lsb_sticky
                // guard and round are quotient bits; the sticky is the remainder (plus
                // the quotient bit that falls off the slice when the top bit is set)
                assign m_q = (top) ? {q[MAN+G-1:1], q[0] | stk} : {q[MAN+G-2:0], stk};
            end
            // division by zero: saturate (the ALU's +-infinity). The exponent is above
            // every valid one with room for the rounding carry: at level 2 the all-ones
            // mantissa rounds up, and the largest exponent of the field wrapped to a
            // negative one, so x / 0 came out 0 (found by Scripts/hw/tb_ula.v)
            // above every exponent -> ula_norm saturates
            assign e_out = (dz) ? {2'b00, {EXP{1'b1}}} : e_q;
            assign m_out = (dz) ? {W{1'b1}} : m_q;
        end
    endgenerate

    assign out = {s_out, e_out, m_out};

endmodule

// DIV / MOD and F_DIV in one array (#151) -------------------------------------
// The integer array (NUBITS rows, an NUBITS-bit divisor) divides the
// magnitudes for DIV/MOD and, when the division starts as an F_DIV (fdiv, op
// 7), the mantissas as ula_fdiv does: the first remainder m1 >> 1, the rows
// taking m1[0] and then zeros, the divisor m2. The float array's K+1 rows are
// this array's first K+1, so the float quotient is the top K+1 quotient bits;
// and the float remainder is nonzero exactly when a later row finds a
// quotient bit or the last remainder is nonzero, which is the sticky. The two
// never hold live data at once (a division is its whole sequence), so one
// array serves them, and F_DIV takes the integer's STG cycles. Yosys (32
// bits, LUT4) and Quartus 23.1 on sapho_all (Cyclone V, seed 1), 2026-11-10:
// 3735 to 3105 LUT4 for DIV, MOD and F_DIV at #FROUND 2; 3255 to 2593 ALMs,
// 1026 to 832 registers, Fmax 37.07 to 38.57 MHz (one seed each; the worst
// path stays the float add's).

module ula_div_sh #(
    parameter int NUBITS = 32,
    parameter int MAN    = 23,
    parameter int EXP    = 8,
    parameter int FROUND = 0,
    parameter int G      = 0,
    parameter int PRE10  = 15,   // see div_array, ula_idiv
    parameter int POST10 = 36,   //   and ula_fdiv: the longer of the two
    parameter int STG    = 5,
    parameter bit BOTH   = 1'b0  // as ula_idiv
) (
    input logic signed [ NUBITS-1 : 0] in1,
    input logic signed [ NUBITS-1 : 0] in2,
    input logic  fdiv,     // this cycle starts an F_DIV
    output logic signed [ NUBITS-1 : 0] quo,
    output logic signed [ NUBITS-1 : 0] rem,
    output logic [MAN+EXP+G+2:0] fout,     // as ula_fdiv's out
    input logic  clk,
    input logic  ce,
    input logic  pick_rem  // as ula_idiv
);

    localparam int K = (FROUND == 0) ? MAN - 1 : (G == 0) ? MAN : MAN + G - 1;
    localparam int R = K + 1;  // the float quotient's bits (< NUBITS)

    // the integer operands, as ula_idiv
    wire        [NUBITS-1:0] a = in1[NUBITS-1] ? -in1 : in1;
    wire        [NUBITS-1:0] b = in2[NUBITS-1] ? -in2 : in2;
    wire        [       1:0] iside = {in1[NUBITS-1] ^ in2[NUBITS-1], in1[NUBITS-1]};

    // the float operands, as ula_fdiv
    wire                     s1 = in1[MAN+EXP];
    wire                     s2 = in2[MAN+EXP];
    wire signed [   EXP+1:0] e1 = {{2{in1[MAN+EXP-1]}}, in1[MAN+EXP-1:MAN]};
    wire signed [   EXP+1:0] e2 = {{2{in2[MAN+EXP-1]}}, in2[MAN+EXP-1:MAN]};
    wire        [   MAN-1:0] m1 = in1[MAN-1:0];
    wire        [   MAN-1:0] m2 = in2[MAN-1:0];
    wire        [   EXP+3:0] fside = {(s1 != s2), e1 - e2 - MAN[EXP+1:0], (m2 == '0)};

    // the array's inputs: the float's zero-extended (NUBITS > MAN in every format)
    wire        [NUBITS : 0] r0_f = {{(NUBITS + 2 - MAN) {1'b0}}, m1[MAN-1:1]};
    wire        [NUBITS-1:0] nb_f = {m1[0], {(NUBITS - 1) {1'b0}}};
    wire        [NUBITS-1:0] d_f = {{(NUBITS - MAN) {1'b0}}, m2};

    wire        [NUBITS : 0] r0 = (fdiv) ? r0_f : '0;
    wire        [NUBITS-1:0] nb = (fdiv) ? nb_f : a;
    wire        [NUBITS-1:0] dd = (fdiv) ? d_f : b;

    logic       [NUBITS-1:0] q;
    logic       [NUBITS : 0] r;
    logic       [ EXP+5 : 0] side;  // {fside, iside}

    div_array #(
        .N(NUBITS),
        .R(NUBITS),
        .S(EXP + 6),
        .STG(STG),
        .PRE10(PRE10),
        .POST10(POST10)
    ) arr (
        .r0(r0),
        .nb(nb),
        .d(dd),
        .side({fside, iside}),
        .q(q),
        .rem(r),
        .side_o(side),
        .clk(clk),
        .ce(ce)
    );

    idiv_out #(
        .NUBITS(NUBITS),
        .BOTH  (BOTH)
    ) ires (
        .q(q),
        .r(r[NUBITS-1:0]),
        .sg(side[1:0]),
        .pick_rem(pick_rem),
        .quo(quo),
        .rem(rem)
    );
    fdiv_slice #(
        .MAN(MAN),
        .EXP(EXP),
        .FROUND(FROUND),
        .G(G)
    ) fres (
        .q(q[NUBITS-1-:R]),
        .stk((|q[NUBITS-1-R:0]) | (|r)),
        .side(side[EXP+5:2]),
        .out(fout)
    );

endmodule

// SGN - takes the sign of the first argument ---------------------------------

module ula_sgn #(
    parameter int NUBITS = 32
) (
    input  logic signed [NUBITS-1:0] in1,
    input  logic signed [NUBITS-1:0] in2,
    output logic signed [NUBITS-1:0] out
);

    assign out = (in1[NUBITS-1] == in2[NUBITS-1]) ? in2 : -in2;

endmodule

// F_SGN - takes the sign of the first argument in float ----------------------

module ula_fsgn #(
    parameter int MAN    = 23,
    parameter int EXP    =  8,
    parameter int FROUND =  0
) (
    input  logic [MAN+EXP:0] in1,
    input  logic [MAN+EXP:0] in2,
    output logic [MAN+EXP:0] out
);

    wire signed [EXP-1:0] e_out = in2[EXP+MAN-1:MAN];
    wire [MAN-1:0] m_out = in2[MAN-1:0];
    wire zero = (FROUND != 0) & (m_out == '0);  // FROUND >= 1: zero stays canonical (+0)
    wire s_out = (zero) ? 1'b0 : in1[EXP+MAN];

    assign out = {s_out, e_out, m_out};

endmodule

// ****************************************************************************
// One-parameter arithmetic operations ****************************************
// ****************************************************************************

// F_NEG - negation of a floating-point number --------------------------------

module ula_fneg #(
    parameter int MAN    = 23,
    parameter int EXP    =  8,
    parameter int FROUND =  0
) (
    input  logic [MAN+EXP:0] in,
    output logic [MAN+EXP:0] out
);

    wire s_in = in[MAN+EXP];
    wire signed [EXP-1:0] e_in = in[MAN+EXP-1:MAN];
    wire [MAN-1:0] m_in = in[MAN-1:0];

    wire zero = (FROUND != 0) & (m_in == '0);  // FROUND >= 1: zero stays canonical (+0)
    wire s_out = (zero) ? 1'b0 : ~s_in;
    wire signed [EXP-1:0] e_out = e_in;
    wire [MAN-1:0] m_out = m_in;

    assign out = {s_out, e_out, m_out};

endmodule

// F_ABS - absolute value of a floating-point number --------------------------

module ula_fabs #(
    parameter int MAN = 23,
    parameter int EXP = 8
) (
    input  logic [MAN+EXP:0] in,
    output logic [MAN+EXP:0] out
);

    wire                  s_out = 1'b0;
    wire signed [EXP-1:0] e_out = in[EXP+MAN-1:MAN];
    wire        [MAN-1:0] m_out = in[MAN-1:0];

    assign out = {s_out, e_out, m_out};

endmodule

// PST - zero if negative -----------------------------------------------------

module ula_pst #(
    parameter int NUBITS = 32
) (
    input  logic [NUBITS-1:0] in,
    output logic [NUBITS-1:0] out
);

    assign out = (in[NUBITS-1]) ? '0 : in;

endmodule

// F_PST - zero if negative for float -----------------------------------------

module ula_fpst #(
    parameter int MAN = 23,
    parameter int EXP = 8
) (
    input  logic [MAN+EXP:0] in,
    output logic [MAN+EXP:0] out
);

    assign out = (in[MAN+EXP]) ? {1'b0, 1'b1, {MAN + EXP - 1{1'b0}}} : in;

endmodule

// NRM - division by a constant -----------------------------------------------

// NUGAIN is a power of two: asmcomp refuses anything else, because `/` by a
// constant that is not one infers a divider (measured at 32 bits: 100 -> 406
// LUT4 / 70 levels, 3 -> 264 / 38) where a power of two is a shift plus the
// sign correction of a truncating division (64 -> 152 / 12).

module ula_nrm #(
    parameter int NUBITS = 32,
    parameter logic signed [NUBITS-1:0] NUGAIN = 1
) (
    input  logic signed [NUBITS-1:0] in,
    output logic signed [NUBITS-1:0] out
);

    // in / NUGAIN, truncated toward zero as C does. NUGAIN is a power of two
    // (asmcomp refuses another), so the division is a shift by K: >>> floors,
    // and a negative input with a remainder (any of its K low bits set) gets 1
    // back to truncate toward zero. It was written as `in/NUGAIN`, a divider the
    // synthesiser then had to simplify (#160). Dropping the low bits alone (a
    // floor, no correction) costs nothing but rounds negatives down, a bias of
    // up to one unit; kept as C, at about 27 LUT4 per unit (Yosys, 32 bits).
    localparam int K = $clog2(NUGAIN);

    generate
        if (K == 0) begin : g_by_one
            assign out = in;
        end else begin : g_by_shift
            // the shift in a signed wire of its own: inside the sum with an unsigned
            // term the whole expression is unsigned, and >>> would shift in zeros
            wire signed [NUBITS-1:0] fl = in >>> K;  // floor(in / 2^K)
            wire                     fix = in[NUBITS-1] & (|in[K-1:0]);  // negative, not exact
            assign out = fl + {{(NUBITS - 1) {1'b0}}, fix};
        end
    endgenerate

endmodule

// I2F - converts int to float ------------------------------------------------

// FROUND 0 converts only the low MAN bits of the word (an int beyond
// +-2^(MAN-1) wraps silently). FROUND >= 1 converts the whole word: the
// magnitude is pre-aligned here so that its top MAN bits (plus the G extra
// bits) go to ula_norm, which truncates (level 1) or rounds (level 2) them.
// Without ALIGN the count here covers only the bits above the mantissa, and
// an int that fits the mantissa leaves the rest of the count to ula_norm's;
// with ALIGN (#155) the count covers the whole word, the result arrives with
// its leading one on top, and it takes ula_norm's direct path, so a program
// whose only counted operation is I2F builds one count and one shift, not
// two. The two give the same bits.

module ula_i2f #(
    parameter int NUBITS = 32,
    parameter int MAN    = 23,
    parameter int EXP    = 8,
    parameter int FROUND = 0,
    parameter int G      = 0,
    parameter bit ALIGN  = 1'b0  // 1: align fully, for ula_norm's direct path
) (
    input logic signed [NUBITS-1 : 0] in,
    output logic [MAN+EXP+G+2:0] out  // exponent 2 bits wider, G extra mantissa bits (see ula_norm)
);

    localparam int W = MAN + G;
    localparam int T = NUBITS - MAN;  // magnitude bits above the mantissa (= EXP+1)

    logic                  s_out;
    logic signed [EXP+1:0] e_out;
    logic        [W-1 : 0] m_out;

    generate
        if (FROUND == 0) begin : g_legacy
            wire [MAN-1:0] lo = in[MAN-1:0];
            wire [MAN-1:0] lm = (lo[MAN-1]) ? -lo : lo;
            assign s_out = lo[MAN-1];
            assign e_out = 0;
            assign m_out = lm;  // G is 0 at this level
        end else begin : g_full
            localparam int LZW = (ALIGN) ? $clog2(NUBITS + 1) : $clog2(T + 1);
            wire  [NUBITS-1:0] neg = -in;
            // unsigned magnitude (2^(NUBITS-1) for the most negative int)
            wire  [NUBITS-1:0] mag = (in[NUBITS-1]) ? neg : in;
            logic [ LZW-1 : 0] lz;
            if (ALIGN) begin : g_whole
                // leading zeros of the whole word (NUBITS for 0, which zman reads as zero)
                ula_lzc #(
                    .W (NUBITS),
                    .CW(LZW)
                ) lzc (
                    .in (mag),
                    .out(lz)
                );
            end else begin : g_top_only
                wire [T-1 : 0] top = mag[NUBITS-1:MAN];
                // leading zeros of the top field, saturating at T (int fits the mantissa)
                int lzi;
                always_comb begin
                    lzi = T;
                    for (int k = 0; k < T; k++) if (top[k]) lzi = T - 1 - k;
                end
                assign lz = lzi[LZW-1:0];
            end
            // leading one at bit NUBITS-1 (without ALIGN, int << T when it fits)
            wire [NUBITS-1:0] magn = mag << lz;
            wire [MAN-1 : 0] mnt = magn[NUBITS-1:T];
            wire [T-1 : 0] xtr = magn[T-1:0];  // the bits below the mantissa
            assign s_out = in[NUBITS-1];
            assign e_out = T[EXP+1:0] - {{(EXP + 2 - LZW) {1'b0}}, lz};  // weight of mnt's LSB
            // guard, round and sticky are written for G = 3: any other G stops the
            // elaboration (#185)
            if (G == 3) begin : g_rne
                assign m_out = {mnt, xtr[T-1], xtr[T-2], |xtr[T-3:0]};  // guard, round, sticky
            end else if (G == 0) begin : g_trunc
                assign m_out = mnt;
            end else begin : g_check
                ula_i2f_G_must_be_0_or_3 g_rule ();
            end
        end
    endgenerate

    assign out = {s_out, e_out, m_out};

endmodule

// F2I - converts float to int ------------------------------------------------

module ula_f2i #(
    parameter int MAN    = 23,
    parameter int EXP    = 8,
    parameter int FROUND = 0,
    parameter bit EXT    = 1'b0    // 1: the shift is done outside, by ula_shift (#156)
) (
    input logic [MAN+EXP : 0] in,
    output logic signed [MAN+EXP : 0] out,
    // EXT: the shift asked of ula_shift, and its result
    output logic [MAN+EXP : 0] x_word,  // the mantissa, widened
    output logic [EXP-1 : 0] x_amt,  // |e|
    output logic x_left,  // e >= 0: a left shift
    input logic [MAN+EXP : 0] x_mag  // x_word shifted by x_amt
);

    wire              s = in[MAN+EXP];
    wire  [  EXP-1:0] e = in[MAN+EXP-1:MAN];
    wire  [  MAN-1:0] m = in[MAN-1:0];

    wire  [  EXP-1:0] shift = (e[EXP-1]) ? -e : e;
    // shift the magnitude (logical), then apply the sign — truncates toward zero,
    // as C/IEEE float->int conversion requires (a signed >>> would floor instead).
    // m_ext widens m (MAN bits) to the final mag width (MAN+EXP+1) so the shift
    // operates at the destination width — Verilator otherwise warns WIDTHEXPAND.
    wire  [MAN+EXP:0] m_ext = {{(EXP + 1) {1'b0}}, m};
    // one shifter for both directions: the left shift (e >= 0) is a right shift
    // of the bit-reversed word, reversed again on the way out (the reversal is
    // wiring); the exponent sign selects
    // With EXT, that shifter is ula_shift's, the same circuit: SHR for e < 0,
    // SHL for e >= 0, a logical shift, 0 from the word's width on.
    logic [MAN+EXP:0] mag;
    assign x_word = m_ext;
    assign x_amt  = shift;
    assign x_left = ~e[EXP-1];
    generate
        if (EXT) begin : g_ext_shift
            assign mag = x_mag;
        end else begin : g_own_shift
            logic [MAN+EXP:0] m_rev, sh_out, sh_rev;
            genvar i;
            for (i = 0; i <= MAN + EXP; i++) begin : g_rev
                assign m_rev[i]  = m_ext[MAN+EXP-i];
                assign sh_rev[i] = sh_out[MAN+EXP-i];
            end
            wire [MAN+EXP:0] sh_in = (e[EXP-1]) ? m_ext : m_rev;
            assign sh_out = sh_in >> shift;
            assign mag    = (e[EXP-1]) ? sh_out : sh_rev;
        end
    endgenerate
    wire [MAN+EXP:0] val = (s) ? -mag : mag;

    // FROUND >= 1: saturate instead of wrapping. A normalized mantissa is at least
    // 2^(MAN-1), so the value reaches 2^(MAN+EXP) as soon as e > EXP.
    wire signed [EXP+1:0] ew = {{2{e[EXP-1]}}, e};
    localparam logic signed [EXP+1:0] EMax = EXP[EXP+1:0];  // at ew's width
    wire ovf = (FROUND != 0) & (ew > EMax);

    assign out = (ovf) ? ((s) ? {1'b1, {(MAN + EXP) {1'b0}}} : {1'b0, {(MAN + EXP) {1'b1}}}) : val;

endmodule

// ****************************************************************************
// Two-parameter logical operations *******************************************
// ****************************************************************************

// AND - bitwise AND (&) ------------------------------------------------------

module ula_and #(
    parameter int NUBITS = 32
) (
    input  logic [NUBITS-1:0] in1,
    input  logic [NUBITS-1:0] in2,
    output logic [NUBITS-1:0] out
);

    assign out = in1 & in2;

endmodule

// ORR - bitwise OR (|) -------------------------------------------------------

module ula_or #(
    parameter int NUBITS = 32
) (
    input  logic [NUBITS-1:0] in1,
    input  logic [NUBITS-1:0] in2,
    output logic [NUBITS-1:0] out
);

    assign out = in1 | in2;

endmodule

// XOR - bitwise XOR (^) ------------------------------------------------------

module ula_xor #(
    parameter int NUBITS = 32
) (
    input  logic [NUBITS-1:0] in1,
    input  logic [NUBITS-1:0] in2,
    output logic [NUBITS-1:0] out
);

    assign out = (in1 ^ in2);

endmodule

// ****************************************************************************
// One-parameter logical operations *******************************************
// ****************************************************************************

// INV - bitwise inversion (~) ------------------------------------------------

module ula_inv #(
    parameter int NUBITS = 32
) (
    input  logic signed [NUBITS-1:0] in,
    output logic signed [NUBITS-1:0] out
);

    assign out = ~in;

endmodule

// ****************************************************************************
// Two-parameter conditional operations ***************************************
// ****************************************************************************

// LAN - if one of the conditions is zero -> outputs zero (&&) ----------------

module ula_lan #(
    parameter int NUBITS = 32
) (
    input  logic [NUBITS-1:0] in1,
    input  logic [NUBITS-1:0] in2,
    output logic [NUBITS-1:0] out
);

    assign out = ((in1 == '0) || (in2 == '0)) ? '0 : {{NUBITS - 1{1'b0}}, 1'b1};

endmodule

// LOR - if one of the conditions is one -> outputs one (||) ------------------

module ula_lor #(
    parameter int NUBITS = 32
) (
    input  logic [NUBITS-1:0] in1,
    input  logic [NUBITS-1:0] in2,
    output logic [NUBITS-1:0] out
);

    assign out = ((in1 == '0) && (in2 == '0)) ? '0 : {{NUBITS - 1{1'b0}}, 1'b1};

endmodule

// ****************************************************************************
// One-parameter conditional operations ***************************************
// ****************************************************************************

// LIN - inverts the condition ------------------------------------------------

module ula_lin #(
    parameter int NUBITS = 32
) (
    input  logic [NUBITS-1:0] in,
    output logic [NUBITS-1:0] out
);

    assign out = (in == '0) ? {{NUBITS - 1{1'b0}}, 1'b1} : '0;

endmodule

// ****************************************************************************
// Comparison operations ******************************************************
// ****************************************************************************

// LES - less than ------------------------------------------------------------

module ula_les #(
    parameter int NUBITS = 32
) (
    input logic signed [NUBITS-1:0] in1,
    input logic signed [NUBITS-1:0] in2,
    output logic [NUBITS-1:0] out
);

    // zero-extend the 1-bit comparison result to NUBITS so Verilator does not
    // warn WIDTHEXPAND on the ASSIGNW. Semantics are unchanged: false -> all
    // zeros, true -> ...0001.
    assign out = {{(NUBITS - 1) {1'b0}}, (in1 < in2)};

endmodule

// F_LES / F_GRE - floating-point comparisons (one unit, in1 < in2 and in1 > in2)

// Lexicographic compare of the raw words: no alignment, so a program that only
// compares floats builds no denormalizer (and the compare no longer waits for
// the shifter). The format has no hidden bit, so the mantissa of a normalized
// value always has its top bit set and the magnitude order is the plain
// unsigned order of {exponent, mantissa} - once the two's-complement exponent
// is biased into unsigned order by flipping its sign bit. A zero mantissa is
// the value zero whatever the exponent field carries (FROUND 0 does not
// canonicalize zeros), so zeros are forced to the bottom of that order and
// their sign bit is ignored: +0 == -0, as they were when the comparison
// subtracted the aligned two's-complement forms.
//
// This relies on a property of every word the machine holds: the mantissa is
// normalized, or the exponent is the minimum one. ula_norm normalizes every
// result, and the constant encoder (f2mf) clamps every denormal to the same
// minimum exponent - which is what keeps the order exact for denormals too
// (sharing the exponent, they are ordered by mantissa, and any normal number
// at that exponent is larger than all of them). An unnormalized mantissa at a
// larger exponent would be misordered, but only an input port writing raw bits
// can produce one; at FROUND >= 1 the same words already break F_MLT/F_DIV,
// which assume normalized operands. Scripts/hw/tb_alu.v checks the order
// against real-valued arithmetic over the words the machine can hold, and
// counts the out-of-format ones separately.

module ula_fcmp #(
    parameter int NUBITS = 32,
    parameter int MAN    = 23,
    parameter int EXP    =  8
) (
    input  logic [NUBITS-1:0] in1,
    input  logic [NUBITS-1:0] in2,
    output logic [NUBITS-1:0] les,
    output logic [NUBITS-1:0] gre   // in1 < in2, in1 > in2
);

    wire               z1 = (in1[MAN-1:0] == '0);  // the value is zero
    wire               z2 = (in2[MAN-1:0] == '0);

    wire               s1 = in1[MAN+EXP] & ~z1;  // a zero is always +0
    wire               s2 = in2[MAN+EXP] & ~z2;

    // magnitude key: exponent with its sign bit flipped, then the mantissa; a zero
    // sorts below every non-zero magnitude (its key cannot be 0 - the mantissa is
    // not zero)
    wire [MAN+EXP-1:0] k1 = (z1) ? '0 : {~in1[MAN+EXP-1], in1[MAN+EXP-2:0]};
    wire [MAN+EXP-1:0] k2 = (z2) ? '0 : {~in2[MAN+EXP-1], in2[MAN+EXP-2:0]};

    wire               ltk = (k1 < k2);
    wire               gtk = (k1 > k2);

    assign les = {{(NUBITS - 1) {1'b0}}, (s1 != s2) ? s1 : (s1) ? gtk : ltk};
    assign gre = {{(NUBITS - 1) {1'b0}}, (s1 != s2) ? s2 : (s1) ? ltk : gtk};

endmodule

// GRE - greater than ---------------------------------------------------------

module ula_gre #(
    parameter int NUBITS = 32
) (
    input logic signed [NUBITS-1:0] in1,
    input logic signed [NUBITS-1:0] in2,
    output logic [NUBITS-1:0] out
);

    assign out = {{(NUBITS - 1) {1'b0}}, (in1 > in2)};

endmodule

// EQU - equal to -------------------------------------------------------------

module ula_equ #(
    parameter int NUBITS = 32
) (
    input  logic [NUBITS-1:0] in1,
    input  logic [NUBITS-1:0] in2,
    output logic [NUBITS-1:0] out
);

    assign out = {{(NUBITS - 1) {1'b0}}, (in1 == in2)};

endmodule

// ****************************************************************************
// Bit-shift operations *******************************************************
// ****************************************************************************

// SHL / SHR / SRS - one right shifter for the three shifts --------------------

// Only one shift ever executes per cycle, so the three barrel shifters are
// folded into one right shifter. A left shift is a right shift of the
// bit-reversed word, reversed again on the way out - the reversal is wiring,
// the two muxes it needs are one LUT level. SRS differs from SHR only in what
// enters from the top: the sign bit instead of zero, which the shift of the
// word widened by that one bit propagates as far as the amount asks - so an
// amount >= NUBITS still gives all zeros (SHL, SHR) or all sign bits (SRS),
// as `<<`, `>>` and `>>>` do. The muxes exist only for the opcodes the
// program has (a program with one shift builds the plain shifter it built
// before), except that F2I, when it shares this shifter (#156), asks for both
// directions, so the ALU then builds it with SHL and SHR (g_op_shift, below).

module ula_shift #(
    parameter int NUBITS = 32,
    parameter int SHL    = 0,
    parameter int SHR    = 0,
    parameter int SRS    = 0
) (
    input  logic [       5:0] op,
    input  logic [NUBITS-1:0] in1,
    input  logic [NUBITS-1:0] in2,  // word, amount
    output logic [NUBITS-1:0] out
);

    // each select is a parameter constant when its shift is the only one the
    // program has, so the muxes fold away and the plain shifter of that opcode
    // remains (measured: a dynamic select on an SHL-only processor cost +19 %)
    wire left = (SHL != 0) & (((SHR | SRS) == 0) | (op == 6'd43));  // SHL: reverse in and out
    wire arith = (SRS != 0) & (((SHL | SHR) == 0) | (op == 6'd45));  // SRS: fill with the sign

    // bit reversal, both ways (wiring)
    logic [NUBITS-1:0] in1_r, y, y_r;
    genvar i;
    generate
        for (i = 0; i < NUBITS; i++) begin : g_rev
            assign in1_r[i] = in1[NUBITS-1-i];
            assign y_r[i]   = y[NUBITS-1-i];
        end
    endgenerate

    wire        [NUBITS-1:0] x = (left) ? in1_r : in1;
    wire                     fill = arith & in1[NUBITS-1];
    wire signed [NUBITS : 0] xe = {fill, x};  // one bit wider: the fill bit is its sign
    wire signed [NUBITS : 0] ye = xe >>> in2;
    assign y   = ye[NUBITS-1:0];

    assign out = (left) ? y_r : y;

endmodule

// ****************************************************************************
// Special operations *********************************************************
// ****************************************************************************

// F_ROT - nearest power of 2 to the square root ------------------------------

module ula_frot #(
    parameter int MAN = 23,
    parameter int EXP = 8
) (
    input  logic [MAN+EXP:0] in,
    output logic [MAN+EXP:0] out  // the float word, final
);

    wire                  s_in = in[MAN+EXP];
    wire signed [EXP-1:0] e_in = in[MAN+EXP-1:MAN];

    wire                  s_out = s_in;
    // half of e + MAN-1, in the output's width: the sum needs a bit more than
    // EXP, and the half fits EXP bits again (MAN < 2^(EXP-1)), so this is the
    // value the EXP-bit form sign-extended, with no 32-bit integer in between
    localparam int                    M_1   = MAN - 1;
    localparam logic signed [EXP+1:0] MAN_1 = M_1     [EXP+1:0];
    localparam logic signed [EXP+1:0] TWO   = 2;                  // a bare 2 is a 32-bit integer
    wire signed [EXP+1:0] e_out = ($signed({{2{e_in[EXP-1]}}, e_in}) + MAN_1) / TWO;
    // The result is the power of two 2^e_out, written here as the normaliser wrote
    // it: the mantissa 100...0 (its top bit set) and the exponent e_out - (MAN-1).
    // It is exact and always in range (e_out - (MAN-1) lies within the exponent's
    // limits since MAN < 2^(EXP-1)), so nothing is left to count, round or
    // saturate: F_ROT is a term of the output mux, not a normaliser input (#159).
    wire signed [EXP+1:0] e_fin = e_out - MAN_1;
    wire        [MAN-1:0] m_top = {1'b1, {(MAN - 1) {1'b0}}};

    assign out = {s_out, e_fin[EXP-1:0], m_top};

endmodule

// F_SCL - scale a float by a power of two: out = in2 * 2^in1 -----------------
// in1 is a signed integer k; the exponent field gets k added to it (value =
// mantissa*2^e), saturating to the EXP-bit range. The mantissa is unchanged, so
// a normalized input stays normalized (no re-normalization needed). The sum is
// one bit wider than the word: k near INT_MAX must saturate up, not wrap to a
// negative sum (exp() of a huge x, whose k F2I saturates). A zero stays the
// canonical zero at FROUND >= 1, as F_NEG/F_SGN keep it: the float == is a
// compare of the words.

module ula_scl #(
    parameter int MAN    = 23,
    parameter int EXP    =  8,
    parameter int FROUND =  0
) (
    input logic signed [MAN+EXP:0] in1,  // k (signed integer)
    input logic [MAN+EXP:0] in2,  // x (normalized float)
    output logic [MAN+EXP:0] out
);

    wire                  s = in2[MAN+EXP];
    wire signed [EXP-1:0] e = in2[MAN+EXP-1:MAN];
    wire        [MAN-1:0] m = in2[MAN-1:0];

    // e + k, at the exponent's width (#161; it was a sum and two compares at the
    // word's): a k of EXP+1 bits (its bits from EXP up all copies of its sign)
    // gives a sum that fits EXP+2 bits, compared with the limits there; a wider k
    // has |k| >= 2^EXP, which takes any e past a limit, so it saturates by k's
    // sign
    wire                  k_fit = (in1[MAN+EXP:EXP] == {(MAN + 1) {in1[MAN+EXP]}});
    wire signed [EXP+1:0] esum = {{2{e[EXP-1]}}, e} + {in1[EXP], in1[EXP:0]};
    localparam logic signed [EXP+1:0] EMAX = {3'b000, {(EXP - 1) {1'b1}}};  //  127 for EXP=8
    localparam logic signed [EXP+1:0] EMIN = {3'b111, {(EXP - 1) {1'b0}}};  // -128 for EXP=8
    wire hi = (k_fit) ? (esum > EMAX) : ~in1[MAN+EXP];
    wire lo = (k_fit) ? (esum < EMIN) : in1[MAN+EXP];
    // A zero stays the zero at every level: adding k to its exponent made, at
    // level 0, a zero with a large exponent, and F_ADD then aligned the other
    // operand to it and shifted it out (ldexp(0, 200) + 1.0 gave 0). At level 0
    // it keeps its sign, as the normaliser's zero does.
    wire zero = (m == '0);

    generate
        if (FROUND == 0) begin : g_legacy
            // the exponent saturates at its ends and the mantissa stays (the
            // normaliser wraps instead; docs/floating-point.md)
            wire signed [EXP-1:0] e_out = (hi) ? EMAX[EXP-1:0] :
                                  (lo) ? EMIN[EXP-1:0] : esum[EXP-1:0];
            assign out = (zero) ? {s, EMIN[EXP-1:0], m} : {s, e_out, m};
        end else begin : g_ranged
            // the normaliser's policy (ula_norm, #184): below the range the result
            // is the canonical zero, above it the largest float of the sign. It kept
            // the mantissa at the clamped exponent, m * 2^EMIN for an underflow
            // (exp() of a very negative x) and m * 2^EMAX for an overflow.
            assign out = (zero | lo) ? {1'b0, EMIN[EXP-1:0], {MAN{1'b0}}} :
                 (hi)        ? {s,    EMAX[EXP-1:0], {MAN{1'b1}}} : {s, esum[EXP-1:0], m};
        end
    endgenerate

endmodule

// XPO - base-2 exponent of a float as a signed int ---------------------------
// value = mantissa_int * 2^e with mantissa_int in [2^(MAN-1),2^MAN) when
// normalized, so floor(log2|x|) = e + (MAN-1). out is that integer, and 0 for
// the all-zero word only. The zero the machine holds (zero mantissa, minimum
// exponent) gives EMIN + MAN-1 (-106 at 32/23/8), the floor of the smallest
// normal: "very small", which suits log(). A denormal (FROUND 0 only) is read
// as if normalized: its leading zeros are not counted.

module ula_xpo #(
    parameter int MAN = 23,
    parameter int EXP = 8
) (
    input logic [MAN+EXP:0] in,
    output logic signed [MAN+EXP:0] out
);

    wire signed [EXP-1:0] e = in[MAN+EXP-1:MAN];
    wire                  nz = |in[MAN+EXP-1:0];  // nonzero magnitude
    // e + (MAN-1) at EXP+1 bits, then sign-extended to the word (#161; the sum was
    // at the word's width): it lies in [-2^(EXP-1) + MAN-1, 2^(EXP-1)-1 + MAN-1],
    // which EXP+1 bits hold since MAN < 2^(EXP-1). The bias is a part-select of an
    // integer localparam, so no tool sees a 32-bit value cut down.
    localparam int                  BInt = MAN - 1;
    localparam logic signed [EXP:0] BIAS = BInt    [EXP:0];  // 22 for MAN 23
    wire signed [EXP:0] xs = {e[EXP-1], e} + BIAS;

    assign out = nz ? {{MAN{xs[EXP]}}, xs} : '0;

endmodule

// ****************************************************************************
// Main Circuit ***************************************************************
// ****************************************************************************

module ula #(
    // General
    parameter int NUBITS = 32,
    parameter int NBMANT = 23,
    parameter int NBEXPO = 8,
    // defaults: the one set named at the top of processor.sv
    parameter logic signed [NUBITS-1:0] NUGAIN = 128,
    // float rounding level (#FROUND): 0 legacy (truncate, exponent wraps, bit-identical
    // to the original datapath), 1 keep the LSB before normalization + saturate/flush
    // + canonical zero, 2 as 1 + round to nearest even (guard/round/sticky bits)
    parameter int FROUND = 0,
    // pipeline options (#PIPELN, #237, #240), added up: 1 the short jump test
    // and read index below, 2 the two-cycle MLT, 4 the two-cycle normaliser
    parameter int PIPELN = 0,

    // two-parameter arithmetic operations
    parameter int ADD   = 0,
    parameter int F_ADD = 0,
    parameter int MLT   = 0,
    parameter int F_MLT = 0,
    parameter int DIV   = 0,
    parameter int F_DIV = 0,
    parameter int MOD   = 0,
    parameter int SGN   = 0,
    parameter int F_SGN = 0,

    // one-parameter arithmetic operations
    parameter int NEG = 0,
    parameter int NEG_M = 0,
    parameter int F_NEG = 0,
    parameter int F_NEG_M = 0,
    parameter int ABS = 0,
    parameter int ABS_M = 0,
    parameter int F_ABS = 0,
    parameter int F_ABS_M = 0,
    parameter int PST = 0,
    parameter int PST_M = 0,
    parameter int F_PST = 0,
    parameter int F_PST_M = 0,
    parameter int NRM = 0,
    parameter int NRM_M = 0,
    parameter int I2F = 0,
    parameter int I2F_M = 0,
    parameter int F2I = 0,
    parameter int F2I_M = 0,

    // two-parameter logical operations
    parameter int AND = 0,
    parameter int ORR = 0,
    parameter int XOR = 0,

    // one-parameter logical operations
    parameter int INV   = 0,
    parameter int INV_M = 0,

    // two-parameter conditional operations
    parameter int LAN = 0,
    parameter int LOR = 0,

    // one-parameter conditional operations
    parameter int LIN   = 0,
    parameter int LIN_M = 0,

    // comparison operations
    parameter int LES   = 0,
    parameter int F_LES = 0,
    parameter int GRE   = 0,
    parameter int F_GRE = 0,
    parameter int EQU   = 0,

    // bit-shift operations
    parameter int SHL = 0,
    parameter int SHR = 0,
    parameter int SRS = 0,

    // special operations
    parameter int F_ROT = 0,
    parameter int F_SU1 = 0,
    parameter int F_SU2 = 0,
    parameter int F_SCL = 0,
    parameter int XPO   = 0,
    parameter int XPO_M = 0,
    // INC k (#203): an ADD whose second operand is 1, not the accumulator
    parameter int INC   = 0,
    // MLH (#241): the high word of the signed product of acc and memory
    parameter int MLH   = 0
) (
    input logic [5:0] op,
    input logic signed [NUBITS-1:0] in1,
    input logic signed [NUBITS-1:0] in2,
    output logic signed [NUBITS-1:0] out,
    // out without the normalised operations and the slots' results (JIZ, LDI)
    output logic [NUBITS-1:0] out_fast,
    output logic fj_ok,
    output logic fj_nz,  // #PIPELN option 1: a load or a compare, and its zero test
    output logic fi_ok,  // #PIPELN option 1: a load or an add, and the read index it gives
    output logic [NUBITS-1:0] fi_idx,
    input logic clk,
    input logic ce,  // the dividers' register cuts; ce: this clock steps (#CKSTEP)
    input logic inc  // INC in execution: the adder takes 1 for in2 (only with INC)
);

    // floating-point rounding level ----------------------------------------------

    // FROUND 2 carries G = 3 extra bits (guard, round, sticky) below the mantissa
    // from the denormalizer / operators up to the normalizer, which rounds them off.
    // The operators also hand the normalizer an exponent 2 bits wider than the
    // format (NUBITS+G+2 wires), so overflow/underflow can be detected there.
    localparam int G = (FROUND == 2) ? 3 : 0;

    // which float operations the program has: the adder's (F_ADD, F_SU1, F_SU2,
    // the denormaliser and the adder) and every one whose result goes through
    // the normaliser (those, F_MLT, F_DIV, I2F, I2F_M)
    localparam bit HasFadd = (F_ADD | F_SU1 | F_SU2) != 0;
    localparam bit HasNorm = HasFadd || ((F_MLT | F_DIV | I2F | I2F_M) != 0);

    // floating-point denormalization circuit -------------------------------------

    logic signed [NBEXPO-1:0] e_out;  // the larger exponent
    logic dn_s_big, dn_s_small;  // operand signs, big/small order
    logic [NBMANT+G-1:0] dn_m_big, dn_m_small;  // aligned magnitudes (+ G extra bits)
    // F_SU1/F_SU2 are 32-bit parameters; cast to 1 bit with `!= 0` so the AND
    // with the 1-bit op-equality stays 1 bit and matches the 1-bit su{1,2} LHS.
    wire su1 = (F_SU1 != 0) & (op == 6'd47);  // invert sign of in1 for F_SU1
    wire su2 = (F_SU2 != 0) & (op == 6'd48);  // invert sign of in2 for F_SU2

    generate
        if (HasFadd) begin : g_op_denorm
            ula_denorm #(
                .MAN(NBMANT),
                .EXP(NBEXPO),
                .G  (G)
            ) denorm (
                .neg1(su1),
                .neg2(su2),
                .in1(in1),
                .in2(in2),
                .e_out(e_out),
                .s_big(dn_s_big),
                .s_small(dn_s_small),
                .m_big(dn_m_big),
                .m_small(dn_m_small)
            );
        end
    endgenerate

    // ADD ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] add;

    // INC k (#203) runs on this adder: k + 1 is an ADD whose second operand is 1.
    // The 1 is chosen at the adder's input, so only the ADD path sees the mux, and
    // only in a program with INC
    logic signed [NUBITS-1:0] add_in2;
    generate
        if (INC != 0) begin : g_add_inc
            assign add_in2 = (inc) ? {{NUBITS - 1{1'b0}}, 1'b1} : in2;
        end else begin : g_add_inc
            assign add_in2 = in2;
        end
    endgenerate

    generate
        if (ADD != 0) begin : g_op_add
            ula_add #(
                .NUBITS(NUBITS)
            ) my_add (
                .in1(in1),
                .in2(add_in2),
                .out(add)
            );
        end else begin : g_op_add
            assign add = '0;
        end
    endgenerate

    // F_ADD ----------------------------------------------------------------------

    logic signed [NUBITS+G+1:0] fadd;

    generate
        if (HasFadd) begin : g_op_fadd
            ula_fadd #(
                .MAN(NBMANT),
                .EXP(NBEXPO),
                .FROUND(FROUND),
                .G(G)
            ) my_fadd (
                .e_in(e_out),
                .s_big(dn_s_big),
                .s_small(dn_s_small),
                .m_big(dn_m_big),
                .m_small(dn_m_small),
                .out(fadd)
            );
        end else begin : g_op_fadd
            assign fadd = {NUBITS + G + 2{1'b0}};
        end
    endgenerate

    // MLT ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] mlt;
    // the mux, before the results a slot gives (#PIPELN options 2 and 4)
    logic [NUBITS-1:0] mux_out, mux_fast;
    logic                     mux_norm;  // op goes through the normaliser
    logic signed [NUBITS-1:0] mlh;  // MLH (#241): the product's high word
    localparam bit MLT2  = ((PIPELN & 2) != 0) && ((MLT | MLH) != 0);
    localparam bit NORM2 = ((PIPELN & 4) != 0) && HasNorm;

    generate
        if ((MLT | MLH) != 0) begin : g_op_mlt
            ula_mlt #(
                .NUBITS(NUBITS),
                .REG(MLT2),
                .HI(MLH != 0)
            ) my_mlt (
                .in1(in1),
                .in2(in2),
                .out(mlt),
                .clk(clk),
                .ce (ce),
                .hi (mlh)
            );
        end else begin : g_op_mlt
            assign mlt = '0;
            assign mlh = '0;
        end
    endgenerate

    // F_MLT ----------------------------------------------------------------------

    logic signed [NUBITS+G+1:0] fmlt;

    generate
        if (F_MLT != 0) begin : g_op_fmlt
            ula_fmlt #(
                .MAN(NBMANT),
                .EXP(NBEXPO),
                .FROUND(FROUND),
                .G(G)
            ) my_fmlt (
                .in1(in1),
                .in2(in2),
                .out(fmlt)
            );
        end else begin : g_op_fmlt
            assign fmlt = {NUBITS + G + 2{1'b0}};
        end
    endgenerate

    // DIV / MOD ------------------------------------------------------------------
    // one divider for both, five cycles (see ula_idiv): DIV/MOD start it, QUO/REM
    // read it four words later. The cycle counts of the two dividers are here
    // once, for the dividers and the simulation's rounding-error monitor (#183);
    // the compilers' copies are ASM_DIV_WORDS_INT and ASM_DIV_WORDS_FLT, and
    // Scripts/check_isa.py fails when they disagree with these or with the STG
    // defaults of ula_idiv and ula_fdiv (#185).

    localparam int IdivStg   = 5;
    localparam int FdivAlone = 4;                                   // F_DIV's own array
    // with an integer division in the program too, F_DIV shares its array (#151)
    localparam bit DivSh     = ((DIV | MOD) != 0) && (F_DIV != 0);
    localparam int FdivStg   = (DivSh) ? IdivStg : FdivAlone;

    logic signed [NUBITS-1:0] div, mod;

    logic signed [NUBITS+G+1:0] fdiv;

    generate
        if (DivSh) begin : g_op_div_sh
            ula_div_sh #(
                .NUBITS(NUBITS),
                .MAN(NBMANT),
                .EXP(NBEXPO),
                .FROUND(FROUND),
                .G(G),
                .STG(IdivStg),
                .BOTH((DIV != 0) && (MOD != 0))
            ) my_div (
                .in1(in1),
                .in2(in2),
                .fdiv(op == 6'd52),  // F_DIV starts it
                .quo(div),
                .rem(mod),
                .fout(fdiv),
                .clk(clk),
                .ce(ce),
                .pick_rem(op == 6'd8)  // REM reads the remainder (MOD)
            );
        end else begin : g_op_div_sh
        end
    endgenerate

    generate
        if (DivSh) begin : g_op_idiv  // the shared divider above gives div and mod
        end else if ((DIV | MOD) != 0) begin : g_op_idiv
            ula_idiv #(
                .NUBITS(NUBITS),
                .STG(IdivStg),
                .BOTH((DIV != 0) && (MOD != 0))
            ) my_idiv (
                .in1(in1),
                .in2(in2),
                .quo(div),
                .rem(mod),
                .clk(clk),
                .ce(ce),
                .pick_rem(op == 6'd8)  // REM reads the remainder (MOD)
            );
        end else begin : g_op_idiv
            assign div = '0;
            assign mod = '0;
        end
    endgenerate

    // F_DIV ----------------------------------------------------------------------
    // four cycles (see ula_fdiv): F_DIV starts it, F_QUO reads it three words later
    // (ALU operation 7)

    generate
        if (DivSh) begin : g_op_fdiv  // the shared divider above gives fdiv
        end else if (F_DIV != 0) begin : g_op_fdiv
            ula_fdiv #(
                .MAN(NBMANT),
                .EXP(NBEXPO),
                .FROUND(FROUND),
                .G(G),
                .STG(FdivStg)
            ) my_fdiv (
                .in1(in1),
                .in2(in2),
                .out(fdiv),
                .clk(clk),
                .ce (ce)
            );
        end else begin : g_op_fdiv
            assign fdiv = {NUBITS + G + 2{1'b0}};
        end
    endgenerate

    // The negators' operand (#193) ------------------------------------------------
    // SGN, NEG, NEG_M, ABS, ABS_M, I2F and I2F_M each negate one operand: in2
    // (the accumulator) or, for the _M forms (ops 12, 16 and 26), in1 (the memory
    // word); one of them runs per cycle. When the program needs a mux to pick that
    // operand (an _M form and a plain one, of NEG/ABS or of I2F), all of them read
    // the one mux, which in each one's cycle picks its own operand: synthesis then
    // finds the same -x in each and keeps one negator. Without a mux each reads its
    // operand directly, and synthesis already merges the negators that read the
    // same wire. Measured (Yosys, 32 bits, 2026-11-09; LUT4, the mean of abc,
    // abc -fast and abc9, since one mapping alone moves by about 10 on the same
    // logic): SGN, NEG and NEG_M 210 -> 176 at every #FROUND; I2F, I2F_M, ABS and
    // ABS_M 607 -> 509 at #FROUND 2 and 370 -> 339 at 0; the other mixes of SGN,
    // NEG and I2F move by less than the mapping does. The integer divider keeps
    // its own |in2|: sharing it would save 41 in a program with DIV, ABS and ABS_M
    // and put this mux before the divider's first row (see ula_idiv, PRE10).

    localparam bit HasNeg2 = (NEG | ABS)   != 0;   // a form on in2
    localparam bit HasNeg1 = (NEG_M | ABS_M) != 0; // a form on in1
    localparam bit UMux    = (HasNeg1 && HasNeg2) || (I2F != 0 && I2F_M != 0);

    // the _M forms read in1
    wire u_m = (NEG_M != 0 && op == 6'd12) ||  // NEG_M
    (ABS_M != 0 && op == 6'd16) ||  // ABS_M
    (I2F_M != 0 && op == 6'd26);  // I2F_M
    wire signed [NUBITS-1:0] u_in = (u_m) ? in1 : in2;  // read only when UMux

    // SGN ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] sgn;
    wire signed [NUBITS-1:0] sgn_in = (UMux) ? u_in : in2;  // in2 in SGN's cycle either way

    generate
        if (SGN != 0) begin : g_op_sgn
            ula_sgn #(
                .NUBITS(NUBITS)
            ) my_sgn (
                .in1(in1),
                .in2(sgn_in),
                .out(sgn)
            );
        end else begin : g_op_sgn
            assign sgn = '0;
        end
    endgenerate

    // F_SGN ----------------------------------------------------------------------

    logic signed [NUBITS-1:0] fsgn;

    generate
        if (F_SGN != 0) begin : g_op_fsgn
            ula_fsgn #(
                .MAN(NBMANT),
                .EXP(NBEXPO),
                .FROUND(FROUND)
            ) my_fsgn (
                .in1(in1),
                .in2(in2),
                .out(fsgn)
            );
        end else begin : g_op_fsgn
            assign fsgn = '0;
        end
    endgenerate

    // NEG, NEG_M, ABS, ABS_M ------------------------------------------------------
    // One negator for the four (#157): NEG is -x and ABS is (x < 0) ? -x : x, on
    // in2 (the accumulator) or, for the _M forms (ops 12 and 16), on in1 (the
    // memory word), and one of them runs per cycle. A mux picks the operand only
    // when the program needs one (see the negators' operand above). Measured
    // (Yosys, LUT4, 32 bits): NEG and NEG_M cost 90 more than NEG alone with a
    // negator each.

    logic signed [NUBITS-1:0] na_in, na_neg;

    generate
        if (UMux) begin : g_na_src
            assign na_in = u_in;
        end else if (HasNeg1) begin : g_na_src
            assign na_in = in1;
        end else begin : g_na_src
            assign na_in = in2;
        end
    endgenerate

    generate
        if (HasNeg1 || HasNeg2) begin : g_op_negabs
            assign na_neg = -na_in;
        end else begin : g_op_negabs
            assign na_neg = '0;
        end
    endgenerate

    // the output mux keeps one leg per operation (t11, t12, t15, t16), each under
    // its own parameter
    wire signed  [NUBITS-1:0] neg = na_neg;
    wire signed  [NUBITS-1:0] negm = na_neg;
    wire signed  [NUBITS-1:0] abs = (na_in[NUBITS-1]) ? na_neg : na_in;
    wire signed  [NUBITS-1:0] absm = abs;

    // F_NEG ----------------------------------------------------------------------

    logic signed [NUBITS-1:0] fneg;

    generate
        if (F_NEG != 0) begin : g_op_fneg
            ula_fneg #(
                .MAN(NBMANT),
                .EXP(NBEXPO),
                .FROUND(FROUND)
            ) my_fneg (
                .in (in2),
                .out(fneg)
            );
        end else begin : g_op_fneg
            assign fneg = '0;
        end
    endgenerate

    // F_NEG_M --------------------------------------------------------------------

    logic signed [NUBITS-1:0] fnegm;

    generate
        if (F_NEG_M != 0) begin : g_op_fnegm
            ula_fneg #(
                .MAN(NBMANT),
                .EXP(NBEXPO),
                .FROUND(FROUND)
            ) my_fnegm (
                .in (in1),
                .out(fnegm)
            );
        end else begin : g_op_fnegm
            assign fnegm = '0;
        end
    endgenerate

    // F_ABS ----------------------------------------------------------------------

    logic signed [NUBITS-1:0] fabs;

    generate
        if (F_ABS != 0) begin : g_op_fabs
            ula_fabs #(
                .MAN(NBMANT),
                .EXP(NBEXPO)
            ) my_fabs (
                .in (in2),
                .out(fabs)
            );
        end else begin : g_op_fabs
            assign fabs = '0;
        end
    endgenerate

    // F_ABS_M --------------------------------------------------------------------

    logic signed [NUBITS-1:0] fabsm;

    generate
        if (F_ABS_M != 0) begin : g_op_fabsm
            ula_fabs #(
                .MAN(NBMANT),
                .EXP(NBEXPO)
            ) my_fabsm (
                .in (in1),
                .out(fabsm)
            );
        end else begin : g_op_fabsm
            assign fabsm = '0;
        end
    endgenerate

    // PST ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] pst;

    generate
        if (PST != 0) begin : g_op_pst
            ula_pst #(
                .NUBITS(NUBITS)
            ) my_pst (
                .in (in2),
                .out(pst)
            );
        end else begin : g_op_pst
            assign pst = '0;
        end
    endgenerate

    // PST_M ----------------------------------------------------------------------

    logic signed [NUBITS-1:0] pstm;

    generate
        if (PST_M != 0) begin : g_op_pstm
            ula_pst #(
                .NUBITS(NUBITS)
            ) my_pstm (
                .in (in1),
                .out(pstm)
            );
        end else begin : g_op_pstm
            assign pstm = '0;
        end
    endgenerate

    // F_PST ----------------------------------------------------------------------

    logic signed [NUBITS-1:0] fpst;

    generate
        if (F_PST != 0) begin : g_op_fpst
            ula_fpst #(
                .MAN(NBMANT),
                .EXP(NBEXPO)
            ) my_fpst (
                .in (in2),
                .out(fpst)
            );
        end else begin : g_op_fpst
            assign fpst = '0;
        end
    endgenerate

    // F_PST_M --------------------------------------------------------------------

    logic signed [NUBITS-1:0] fpstm;

    generate
        if (F_PST_M != 0) begin : g_op_fpstm
            ula_fpst #(
                .MAN(NBMANT),
                .EXP(NBEXPO)
            ) my_fpstm (
                .in (in1),
                .out(fpstm)
            );
        end else begin : g_op_fpstm
            assign fpstm = '0;
        end
    endgenerate

    // NRM ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] nrm;

    generate
        if (NRM != 0) begin : g_op_nrm
            ula_nrm #(
                .NUBITS(NUBITS),
                .NUGAIN(NUGAIN)
            ) my_nrm (
                .in (in2),
                .out(nrm)
            );
        end else begin : g_op_nrm
            assign nrm = '0;
        end
    endgenerate

    // NRM_M ----------------------------------------------------------------------

    logic signed [NUBITS-1:0] nrmm;

    generate
        if (NRM_M != 0) begin : g_op_nrmm
            ula_nrm #(
                .NUBITS(NUBITS),
                .NUGAIN(NUGAIN)
            ) my_nrmm (
                .in (in1),
                .out(nrmm)
            );
        end else begin : g_op_nrmm
            assign nrmm = '0;
        end
    endgenerate

    // I2F and I2F_M --------------------------------------------------------------
    // One converter for both (#154), as for F2I: I2F converts in2 (the
    // accumulator; F_INN and PF_INN too, which read a port into it), I2F_M in1
    // (the memory word), one per cycle. With both, a mux picks the operand by the
    // operation (I2F_M is op 26), the one the negators share (#193, above); with
    // one, no mux, unless NEG/ABS need it. Sharing took a program with both from
    // 667 to 521 LUT4 at #FROUND 2 and from 322 to 297 at level 0, the mux
    // included (Yosys, 32 bits, CHANGELOG of #154).

    logic signed [  NUBITS-1 : 0] i2f_in;
    logic signed [NUBITS+G+1 : 0] i2f_out;

    generate
        if (UMux) begin : g_i2f_src
            assign i2f_in = u_in;
        end else if (I2F_M != 0) begin : g_i2f_src
            assign i2f_in = in1;
        end else begin : g_i2f_src
            assign i2f_in = in2;
        end
    endgenerate

    // I2F aligns itself and takes the normaliser's direct path when no add needs
    // the leading-zero count anyway (#155): then the normaliser builds no count
    // for I2F, and I2F's own count covers the whole word. With an add the count
    // is there already, and I2F keeps its short count of the top field.
    localparam bit I2fD = (FROUND != 0) && !HasFadd;

    generate
        if ((I2F | I2F_M) != 0) begin : g_op_i2f
            ula_i2f #(
                .NUBITS(NUBITS),
                .MAN(NBMANT),
                .EXP(NBEXPO),
                .FROUND(FROUND),
                .G(G),
                .ALIGN(I2fD)
            ) my_i2f (
                .in (i2f_in),
                .out(i2f_out)
            );
        end else begin : g_op_i2f
            assign i2f_out = {NUBITS + G + 2{1'b0}};
        end
    endgenerate

    // norm_mux keeps one leg per operation (l25, l26), each under its parameter
    wire signed [NUBITS+G+1:0] i2f = i2f_out;
    wire signed [NUBITS+G+1:0] i2fm = i2f_out;

    // F2I and F2I_M --------------------------------------------------------------
    // One converter for both (#153): F2I converts in2 (the accumulator), F2I_M in1
    // (the memory word), and only one operation runs per cycle. With both in the
    // program, a mux picks the operand by the operation (F2I_M is op 28); with one,
    // the converter takes that operand directly and no mux is built. Two converters
    // cost 317 LUT4 more than one (Yosys, 32 bits, #FROUND 2, 2026-11-08), the mux
    // about 32.

    logic signed [NUBITS-1:0] f2i_in, f2i_out;

    generate
        if (F2I != 0 && F2I_M != 0) begin : g_f2i_src
            assign f2i_in = (op == 6'd28) ? in1 : in2;  // F2I_M
        end else if (F2I_M != 0) begin : g_f2i_src
            assign f2i_in = in1;
        end else begin : g_f2i_src
            assign f2i_in = in2;
        end
    endgenerate

    // F2I's shift, done by ula_shift when the program also shifts (#156): the
    // same circuit, and the two never run in the same cycle
    localparam bit HasSh  = (SHL | SHR | SRS) != 0;
    localparam bit HasF2i = (F2I | F2I_M) != 0;
    localparam bit F2iSh  = HasSh && HasF2i;

    logic [NUBITS-1:0] f2i_xword, f2i_xmag;
    logic [NBEXPO-1:0] f2i_xamt;
    logic              f2i_xleft;

    generate
        if (HasF2i) begin : g_op_f2i
            ula_f2i #(
                .MAN(NBMANT),
                .EXP(NBEXPO),
                .FROUND(FROUND),
                .EXT(F2iSh)
            ) my_f2i (
                .in(f2i_in),
                .out(f2i_out),
                .x_word(f2i_xword),
                .x_amt(f2i_xamt),
                .x_left(f2i_xleft),
                .x_mag(f2i_xmag)
            );
        end else begin : g_op_f2i
            assign f2i_out   = '0;
            assign f2i_xword = '0;
            assign f2i_xamt  = '0;
            assign f2i_xleft = 1'b0;
        end
    endgenerate

    // the output mux keeps one leg per operation (t27, t28), each under its own
    // parameter, both reading the one converter
    wire signed  [NUBITS-1:0] f2i = f2i_out;
    wire signed  [NUBITS-1:0] f2im = f2i_out;

    // AND ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] ann;

    generate
        if (AND != 0) begin : g_op_ann
            ula_and #(
                .NUBITS(NUBITS)
            ) my_and (
                .in1(in1),
                .in2(in2),
                .out(ann)
            );
        end else begin : g_op_ann
            assign ann = '0;
        end
    endgenerate

    // ORR ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] orr;

    generate
        if (ORR != 0) begin : g_op_orr
            ula_or #(
                .NUBITS(NUBITS)
            ) my_orr (
                .in1(in1),
                .in2(in2),
                .out(orr)
            );
        end else begin : g_op_orr
            assign orr = '0;
        end
    endgenerate

    // XOR ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] cor;

    generate
        if (XOR != 0) begin : g_op_cor
            ula_xor #(
                .NUBITS(NUBITS)
            ) my_xor (
                .in1(in1),
                .in2(in2),
                .out(cor)
            );
        end else begin : g_op_cor
            assign cor = '0;
        end
    endgenerate

    // INV ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] inv;

    generate
        if (INV != 0) begin : g_op_inv
            ula_inv #(
                .NUBITS(NUBITS)
            ) my_inv (
                .in (in2),
                .out(inv)
            );
        end else begin : g_op_inv
            assign inv = '0;
        end
    endgenerate

    // INV_M ----------------------------------------------------------------------

    logic signed [NUBITS-1:0] invm;

    generate
        if (INV_M != 0) begin : g_op_invm
            ula_inv #(
                .NUBITS(NUBITS)
            ) my_invm (
                .in (in1),
                .out(invm)
            );
        end else begin : g_op_invm
            assign invm = '0;
        end
    endgenerate

    // LAN ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] lan;

    generate
        if (LAN != 0) begin : g_op_lan
            ula_lan #(
                .NUBITS(NUBITS)
            ) my_lan (
                .in1(in1),
                .in2(in2),
                .out(lan)
            );
        end else begin : g_op_lan
            assign lan = '0;
        end
    endgenerate

    // LOR ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] lor;

    generate
        if (LOR != 0) begin : g_op_lor
            ula_lor #(
                .NUBITS(NUBITS)
            ) my_lor (
                .in1(in1),
                .in2(in2),
                .out(lor)
            );
        end else begin : g_op_lor
            assign lor = '0;
        end
    endgenerate

    // LIN ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] lin;

    generate
        if (LIN != 0) begin : g_op_lin
            ula_lin #(
                .NUBITS(NUBITS)
            ) my_lin (
                .in (in2),
                .out(lin)
            );
        end else begin : g_op_lin
            assign lin = '0;
        end
    endgenerate

    // LIN_M ----------------------------------------------------------------------

    logic signed [NUBITS-1:0] linm;

    generate
        if (LIN_M != 0) begin : g_op_linm
            ula_lin #(
                .NUBITS(NUBITS)
            ) my_linm (
                .in (in1),
                .out(linm)
            );
        end else begin : g_op_linm
            assign linm = '0;
        end
    endgenerate

    // LES ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] les;

    generate
        if (LES != 0) begin : g_op_les
            ula_les #(
                .NUBITS(NUBITS)
            ) my_les (
                .in1(in1),
                .in2(in2),
                .out(les)
            );
        end else begin : g_op_les
            assign les = '0;
        end
    endgenerate

    // F_LES ----------------------------------------------------------------------

    logic signed [NUBITS-1:0] fles;

    // one comparator serves F_LES and F_GRE (in1 < in2 and in1 > in2 on the raw words)
    logic signed [NUBITS-1:0] fcmp_les, fcmp_gre;
    generate
        if ((F_LES | F_GRE) != 0) begin : g_op_fcmp
            ula_fcmp #(
                .NUBITS(NUBITS),
                .MAN(NBMANT),
                .EXP(NBEXPO)
            ) my_fcmp (
                .in1(in1),
                .in2(in2),
                .les(fcmp_les),
                .gre(fcmp_gre)
            );
        end else begin : g_op_fcmp
            assign fcmp_les = '0;
            assign fcmp_gre = '0;
        end
    endgenerate
    generate
        if (F_LES != 0) begin : g_op_fles
            assign fles = fcmp_les;
        end else begin : g_op_fles
            assign fles = '0;
        end
    endgenerate

    // GRE ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] gre;

    generate
        if (GRE != 0) begin : g_op_gre
            ula_gre #(
                .NUBITS(NUBITS)
            ) my_gre (
                .in1(in1),
                .in2(in2),
                .out(gre)
            );
        end else begin : g_op_gre
            assign gre = '0;
        end
    endgenerate

    // F_GRE ----------------------------------------------------------------------

    logic signed [NUBITS-1:0] fgre;

    generate
        if (F_GRE != 0) begin : g_op_fgre
            assign fgre = fcmp_gre;
        end else begin : g_op_fgre
            assign fgre = '0;
        end
    endgenerate

    // EQU ------------------------------------------------------------------------

    logic signed [NUBITS-1:0] equ;

    generate
        if (EQU != 0) begin : g_op_equ
            ula_equ #(
                .NUBITS(NUBITS)
            ) my_equ (
                .in1(in1),
                .in2(in2),
                .out(equ)
            );
        end else begin : g_op_equ
            assign equ = '0;
        end
    endgenerate

    // SHL / SHR / SRS ------------------------------------------------------------

    // one right shifter serves the three shifts (see ula_shift); each opcode
    // still keeps its own mux input, and an absent one is 0
    logic signed [NUBITS-1:0] shl, shr, srs, sh_out;

    // with F2I sharing it, the shifter takes F2I's word and amount in F2I's
    // cycles (ops 27, 28) as an SHL or an SHR, so it is built with both
    // directions; otherwise it is the program's shifts alone
    generate
        if (F2iSh) begin : g_op_shift
            wire f2i_now = (op == 6'd27) | (op == 6'd28);  // F2I, F2I_M
            wire [5:0] sh_op = (f2i_now) ? ((f2i_xleft) ? 6'd43 : 6'd44) : op;  // as SHL, SHR
            wire [NUBITS-1:0] sh_a = (f2i_now) ? f2i_xword : in1;
            wire [NUBITS-1:0] sh_b = (f2i_now) ? {{(NUBITS - NBEXPO) {1'b0}}, f2i_xamt} : in2;
            ula_shift #(
                .NUBITS(NUBITS),
                .SHL(1),
                .SHR(1),
                .SRS(SRS)
            ) my_shift (
                .op (sh_op),
                .in1(sh_a),
                .in2(sh_b),
                .out(sh_out)
            );
            assign f2i_xmag = sh_out;
        end else if (HasSh) begin : g_op_shift
            ula_shift #(
                .NUBITS(NUBITS),
                .SHL(SHL),
                .SHR(SHR),
                .SRS(SRS)
            ) my_shift (
                .op (op),
                .in1(in1),
                .in2(in2),
                .out(sh_out)
            );
            assign f2i_xmag = '0;
        end else begin : g_op_shift
            assign sh_out   = '0;
            assign f2i_xmag = '0;
        end
    endgenerate
    generate
        if (SHL != 0) begin : g_op_shl
            assign shl = sh_out;
        end else begin : g_op_shl
            assign shl = '0;
        end
    endgenerate
    generate
        if (SHR != 0) begin : g_op_shr
            assign shr = sh_out;
        end else begin : g_op_shr
            assign shr = '0;
        end
    endgenerate
    generate
        if (SRS != 0) begin : g_op_srs
            assign srs = sh_out;
        end else begin : g_op_srs
            assign srs = '0;
        end
    endgenerate

    // F_ROT ----------------------------------------------------------------------

    logic signed [NUBITS-1:0] frot;

    generate
        if (F_ROT != 0) begin : g_op_frot
            ula_frot #(
                .MAN(NBMANT),
                .EXP(NBEXPO)
            ) my_frot (
                .in (in2),
                .out(frot)
            );
        end else begin : g_op_frot
            assign frot = '0;
        end
    endgenerate

    // F_SCL / XPO / XPO_M --------------------------------------------------------
    // XPO reads in2 (acc), XPO_M reads in1 (memory) -- mirrors F2I/F2I_M.

    logic signed [NUBITS-1:0] fscl;

    generate
        if (F_SCL != 0) begin : g_op_fscl
            ula_scl #(
                .MAN(NBMANT),
                .EXP(NBEXPO),
                .FROUND(FROUND)
            ) my_scl (
                .in1(in1),
                .in2(in2),
                .out(fscl)
            );
        end else begin : g_op_fscl
            assign fscl = '0;
        end
    endgenerate

    logic signed [NUBITS-1:0] xpo;

    generate
        if (XPO != 0) begin : g_op_xpo
            ula_xpo #(
                .MAN(NBMANT),
                .EXP(NBEXPO)
            ) my_xpo (
                .in (in2),
                .out(xpo)
            );
        end else begin : g_op_xpo
            assign xpo = '0;
        end
    endgenerate

    logic signed [NUBITS-1:0] xpom;

    generate
        if (XPO_M != 0) begin : g_op_xpom
            ula_xpo #(
                .MAN(NBMANT),
                .EXP(NBEXPO)
            ) my_xpom (
                .in (in1),
                .out(xpom)
            );
        end else begin : g_op_xpom
            assign xpom = '0;
        end
    endgenerate

    // normaliser and its operand mux --------------------------------------------

    logic signed [NUBITS-1:0] smx;

    generate
        if (HasNorm) begin : g_op_smx
            norm_mux #(
                .NUBITS(NUBITS),
                .NBMANT(NBMANT),
                .NBEXPO(NBEXPO),
                .FROUND(FROUND),
                .G(G),
                // someone needs the leading-zero count
                .LZC(HasFadd || (!I2fD && (I2F | I2F_M) != 0) ||
                     (FROUND == 0 && (F_MLT | F_DIV) != 0)),
                // someone takes the direct path
                .DIR((FROUND != 0) && ((F_MLT | F_DIV) != 0 || (I2fD && (I2F | I2F_M) != 0))),
                .F_ADD(F_ADD),
                .F_SU1(F_SU1),
                .F_SU2(F_SU2),
                .F_MLT(F_MLT),
                .F_DIV(F_DIV),
                .I2F(I2F),
                .I2F_M(I2F_M),
                .I2fD(I2fD),
                .REG(NORM2)
            ) norm_mux (
                .clk (clk),
                .ce  (ce),
                .op  (op),
                .fadd(fadd),
                .fmlt(fmlt),
                .fdiv(fdiv),
                .i2f (i2f),
                .i2fm(i2fm),
                .out (smx)
            );
        end else begin : g_op_smx
            assign smx = '0;
        end
    endgenerate

    // main mux -------------------------------------------------------------------

    ula_mux #(
        .NUBITS(NUBITS),
        .MLT2(MLT2),
        .NORM2(NORM2),
        .MLH(MLH),
        .ADD(ADD),
        .F_ADD(F_ADD),
        .MLT(MLT),
        .F_MLT(F_MLT),
        .DIV(DIV),
        .F_DIV(F_DIV),
        .MOD(MOD),
        .SGN(SGN),
        .F_SGN(F_SGN),
        .NEG(NEG),
        .NEG_M(NEG_M),
        .F_NEG(F_NEG),
        .F_NEG_M(F_NEG_M),
        .ABS(ABS),
        .ABS_M(ABS_M),
        .F_ABS(F_ABS),
        .F_ABS_M(F_ABS_M),
        .PST(PST),
        .PST_M(PST_M),
        .F_PST(F_PST),
        .F_PST_M(F_PST_M),
        .NRM(NRM),
        .NRM_M(NRM_M),
        .I2F(I2F),
        .I2F_M(I2F_M),
        .F2I(F2I),
        .F2I_M(F2I_M),
        .AND(AND),
        .ORR(ORR),
        .XOR(XOR),
        .INV(INV),
        .INV_M(INV_M),
        .LAN(LAN),
        .LOR(LOR),
        .LIN(LIN),
        .LIN_M(LIN_M),
        .LES(LES),
        .F_LES(F_LES),
        .GRE(GRE),
        .F_GRE(F_GRE),
        .EQU(EQU),
        .SHL(SHL),
        .SHR(SHR),
        .SRS(SRS),
        .F_ROT(F_ROT),
        .F_SU1(F_SU1),
        .F_SU2(F_SU2),
        .F_SCL(F_SCL),
        .XPO(XPO),
        .XPO_M(XPO_M)
    ) ula_mux (
        .op(op),
        .in1(in1),
        .in2(in2),
        .add(add),
        .mlt(mlt),
        .mlh(mlh),
        .div(div),
        .mod(mod),
        .sgn(sgn),
        .fsgn(fsgn),
        .neg(neg),
        .negm(negm),
        .fneg(fneg),
        .fnegm(fnegm),
        .abs(abs),
        .absm(absm),
        .fabs(fabs),
        .fabsm(fabsm),
        .pst(pst),
        .pstm(pstm),
        .fpst(fpst),
        .fpstm(fpstm),
        .nrm(nrm),
        .nrmm(nrmm),
        .f2i(f2i),
        .f2im(f2im),
        .ann(ann),
        .orr(orr),
        .cor(cor),
        .inv(inv),
        .invm(invm),
        .lan(lan),
        .lor(lor),
        .lin(lin),
        .linm(linm),
        .les(les),
        .fles(fles),
        .gre(gre),
        .fgre(fgre),
        .equ(equ),
        .shl(shl),
        .shr(shr),
        .srs(srs),
        .smx(smx),
        .fscl(fscl),
        .xpo(xpo),
        .xpom(xpom),
        .frot(frot),
        .out(mux_out),
        .out_fast(mux_fast),
        .is_norm(mux_norm)
    );

    // The slots. With #PIPELN option 2 (#237) the cycle after an MLT gives its
    // product, with option 4 (#240) the cycle after a normalised operation gives
    // its result, whatever instruction is in that cycle; asmcomp fills the slot
    // or puts a NOP there (asm_mltslot). out_fast leaves these results out:
    // asmcomp also puts a NOP between a slot and a JIZ/JNZ/LDI/ILI right after
    // it, so the jump and the read index, which take out_fast without option 1,
    // never need them, and neither the multiplier nor the normaliser reaches the PC
    logic mlt_d, mlh_d, norm_d;
    generate
        if (MLT2 && MLT != 0) begin : g_mlt_slot
            logic d;
            always_ff @(posedge clk) if (ce) d <= (op == 6'd4);  // MLT
            assign mlt_d = d;
        end else begin : g_mlt_slot
            assign mlt_d = 1'b0;
        end
    endgenerate
    generate
        if (MLT2 && MLH != 0) begin : g_mlh_slot
            logic d;
            always_ff @(posedge clk) if (ce) d <= (op == 6'd53);  // MLH
            assign mlh_d = d;
        end else begin : g_mlh_slot
            assign mlh_d = 1'b0;
        end
    endgenerate
    generate
        if (NORM2) begin : g_norm_slot
            logic d;
            always_ff @(posedge clk) if (ce) d <= mux_norm;
            assign norm_d = d;
        end else begin : g_norm_slot
            assign norm_d = 1'b0;
        end
    endgenerate
    assign out      = (mlt_d) ? mlt : (mlh_d) ? mlh : (norm_d) ? smx : mux_out;
    assign out_fast = mux_fast;

    // #PIPELN option 1 (#237): the producers a JIZ/JNZ or an LDI/ILI can follow
    // with no slot. A load (op 1: LOD, P_LOD, LDI, ILI, SET_P, POP) gives in1, a
    // compare its bit, an add (op 2: ADD, S_ADD, INC, P_INC) the adder; any other
    // producer, the registered acc (core.sv), after a NOP asmcomp puts there
    generate
        if ((PIPELN & 1) != 0) begin : g_short_test
            assign fj_ok = (op == 6'd1)  // LOD
                | ((LES != 0) & (op == 6'd38))
                | ((F_LES != 0) & (op == 6'd39))
                | ((GRE != 0) & (op == 6'd40))
                | ((F_GRE != 0) & (op == 6'd41))
                | ((EQU != 0) & (op == 6'd42));
            assign fj_nz = (op == 6'd1) ? |in1  // LOD
                : (op == 6'd38) ? les[0]  // LES
                : (op == 6'd39) ? fles[0]  // F_LES
                : (op == 6'd40) ? gre[0]  // GRE
                : (op == 6'd41) ? fgre[0]  // F_GRE
                : equ[0];  // EQU
            assign fi_ok = (op == 6'd1) | ((ADD != 0) & (op == 6'd2));  // LOD
            assign fi_idx = (op == 6'd1) ? in1 : add;  // LOD, else ADD
        end else begin : g_short_test
            assign fj_ok  = 1'b0;
            assign fj_nz  = 1'b0;
            assign fi_ok  = 1'b0;
            assign fi_idx = '0;
        end
    endgenerate

    // ----------------------------------------------------------------------------
    // flags (simulation) ---------------------------------------------------------
    // ----------------------------------------------------------------------------

`ifdef YANC_SIM_VIS  // --------------------------------------------------------

    // the inputs and the operation of the last cycles -----------------------------
    // A division's result reaches out STG-1 cycles after the inputs that started
    // it (the dividers above): at QUO / REM / F_QUO, in1 is mem[0] and in2 the
    // accumulator of that cycle, not the division's. The monitor compares out
    // with the inputs of STG-1 cycles before (#183): asmcomp puts every read
    // that far from its start, and the start runs no division operation (#113).
    // one more for F_QUO's slot (#PIPELN option 4)
    localparam int HIST = ((IdivStg > FdivStg) ? IdivStg : FdivStg);
    logic [NUBITS-1:0] h_in1[1:HIST];
    logic [NUBITS-1:0] h_in2[1:HIST];
    initial
        for (int hj = 1; hj <= HIST; hj++) begin
            h_in1[hj] = 0;
            h_in2[hj] = 0;
        end
    always @(posedge clk)
        if (ce) begin
            h_in1[1] <= in1;
            h_in2[1] <= in2;
            for (int hj = 2; hj <= HIST; hj++) begin
                h_in1[hj] <= h_in1[hj-1];
                h_in2[hj] <= h_in2[hj-1];
            end
        end
    // DIV / MOD that started it
    wire [NUBITS-1:0] idv1 = h_in1[IdivStg-1], idv2 = h_in2[IdivStg-1];
    logic [NUBITS-1:0] fdv1, fdv2;  // F_DIV that started it (below)

    // the slots (#PIPELN options 2 and 4): an MLT or a normalised operation gives
    // its result in the cycle after its own, so the monitor checks it there,
    // against the inputs and the operation of the cycle before; in the
    // operation's own cycle out is the acc it keeps, and the monitor shows 0
    logic [5:0] h_op = 6'd0;  // NOP
    always_ff @(posedge clk) if (ce) h_op <= op;
    wire in_slot = mlt_d | mlh_d | norm_d;  // the cycle that gives the result
    // an operation waiting for its slot
    wire to_slot = (MLT2 && (op == 6'd4 || op == 6'd53))  // MLT, MLH
    || (NORM2 && mux_norm);  // normalised
    // all ones: no operation, the monitor shows 0
    wire [5:0] m_op = (in_slot) ? h_op : (to_slot) ? {6{1'b1}} : op;
    wire [NUBITS-1:0] m_in1 = (in_slot) ? h_in1[1] : in1;
    wire [NUBITS-1:0] m_in2 = (in_slot) ? h_in2[1] : in2;
    // F_QUO in its slot: a cycle further back
    assign fdv1 = (in_slot) ? h_in1[FdivStg] : h_in1[FdivStg-1];
    assign fdv2 = (in_slot) ? h_in2[FdivStg] : h_in2[FdivStg-1];

    // get the signed mantissa and the exponent of inputs and output --------------

    // signed mantissa = +/- the NBMANT-bit magnitude. Width is NBMANT+1 (sign +
    // magnitude) so the assign is symmetric -- a 32-bit integer here would make the
    // RHS narrower than the LHS and Verilator flags WIDTHEXPAND.
    logic signed [  NBMANT:0] sm_in1;  // signed mantissa of in1
    logic signed [  NBMANT:0] sm_in2;  // signed mantissa of in2
    logic signed [  NBMANT:0] sm_out;  // signed mantissa of out

    // exponent = NBEXPO-bit signed field; size the reg to match so the assign is
    // symmetric (a 32-bit integer would be wider than the RHS -> WIDTHEXPAND).
    logic signed [NBEXPO-1:0] e_in1;  // exponent of in1
    logic signed [NBEXPO-1:0] e_in2;  // exponent of in2
    logic signed [NBEXPO-1:0] e_ouu;  // exponent of out
    logic signed [NBMANT:0] sm_fd1, sm_fd2;  // the same for F_DIV's inputs (fdv1, fdv2)
    logic signed [NBEXPO-1:0] e_fd1, e_fd2;

    // asmcomp checks the float format only when the program uses float, so a
    // processor without float may carry an NBMANT/NBEXPO that does not fit the
    // word (the defaults 23/8 under #NUBITS 16): the fields would be selected out
    // of range. Then the float view stays at zero.
    generate
        if (NBMANT + NBEXPO + 1 == NUBITS) begin : g_fview
            assign sm_in1 = (m_in1[NBMANT+NBEXPO]) ? -$signed(
                {1'b0, m_in1[NBMANT-1:0]}
            ) : $signed(
                {1'b0, m_in1[NBMANT-1:0]}
            );
            assign sm_in2 = (m_in2[NBMANT+NBEXPO]) ? -$signed(
                {1'b0, m_in2[NBMANT-1:0]}
            ) : $signed(
                {1'b0, m_in2[NBMANT-1:0]}
            );
            assign sm_out = (out[NBMANT+NBEXPO]) ? -$signed(
                {1'b0, out[NBMANT-1:0]}
            ) : $signed(
                {1'b0, out[NBMANT-1:0]}
            );
            assign sm_fd1 = (fdv1[NBMANT+NBEXPO]) ? -$signed(
                {1'b0, fdv1[NBMANT-1:0]}
            ) : $signed(
                {1'b0, fdv1[NBMANT-1:0]}
            );
            assign sm_fd2 = (fdv2[NBMANT+NBEXPO]) ? -$signed(
                {1'b0, fdv2[NBMANT-1:0]}
            ) : $signed(
                {1'b0, fdv2[NBMANT-1:0]}
            );
            assign e_in1 = $signed(m_in1[NBMANT+NBEXPO-1:NBMANT]);
            assign e_in2 = $signed(m_in2[NBMANT+NBEXPO-1:NBMANT]);
            assign e_ouu = $signed(out[NBMANT+NBEXPO-1:NBMANT]);
            assign e_fd1 = $signed(fdv1[NBMANT+NBEXPO-1:NBMANT]);
            assign e_fd2 = $signed(fdv2[NBMANT+NBEXPO-1:NBMANT]);
        end else begin : g_fview
            assign sm_in1 = '0;
            assign sm_in2 = '0;
            assign sm_out = '0;
            assign sm_fd1 = '0;
            assign sm_fd2 = '0;
            assign e_in1  = '0;
            assign e_in2  = '0;
            assign e_ouu  = '0;
            assign e_fd1  = '0;
            assign e_fd2  = '0;
        end
    endgenerate

    // always @(*) from here on: Icarus warns of a real in an always_comb, on every run
    // verilog_lint: waive-start always-comb

    // get the real values of inputs and output -----------------------------------

    real r_in1;
    always @(*) r_in1 = sm_in1 * $pow(2.0, e_in1);  // real value of in1
    real r_in2;
    always @(*) r_in2 = sm_in2 * $pow(2.0, e_in2);  // real value of in2
    real r_out;
    always @(*) r_out = sm_out * $pow(2.0, e_ouu);  // real value of out
    real r_fd1;
    always @(*) r_fd1 = sm_fd1 * $pow(2.0, e_fd1);  // real value of F_DIV's in1
    real r_fd2;
    always @(*) r_fd2 = sm_fd2 * $pow(2.0, e_fd2);  // real value of F_DIV's in2

    // compute rounding error for float -------------------------------------------

    real delta_float;

    always @(*) begin
        case (m_op)
            6'd3   : delta_float = (r_in1 + r_in2) - r_out; // F_ADD
            6'd5   : delta_float = (r_in1 * r_in2) - r_out; // F_MLT
            6'd7   : delta_float = (r_fd1 / r_fd2) - r_out; // F_DIV, read by F_QUO
            6'd47  : delta_float = (r_in2 - r_in1) - r_out; // F_SU1
            6'd48  : delta_float = (r_in1 - r_in2) - r_out; // F_SU2
            default: delta_float = 0;
        endcase
    end

    // compute rounding error for int ---------------------------------------------

    real in1r;
    always @(*) in1r = m_in1;
    real in2r;
    always @(*) in2r = m_in2;

    real val_add;
    always @(*) val_add = in1r + $itor(add_in2);  // INC adds 1, not in2
    real val_mlt;
    always @(*) val_mlt = in1r * in2r;
    // a division: the inputs of the DIV / MOD that started it (QUO / REM read
    // it IdivStg-1 cycles later, and one start serves both)
    wire signed [NUBITS-1:0] idv1s = idv1, idv2s = idv2;
    real idv1r;
    always @(*) idv1r = idv1s;
    real idv2r;
    always @(*) idv2r = idv2s;
    real val_div;
    always @(*) val_div = idv1r / idv2r;
    // integer remainder: compute it on the integer inputs (same value as the real
    // modulo for integer operands) -- a real `%` makes Verilator implicitly convert
    // real->int (REALCVT) and is non-standard Verilog anyway.
    real val_mod;
    always @(*) val_mod = idv1s % idv2s;

    real delta_int;

    always @(*) begin
        case (m_op)
            6'd2   : delta_int = val_add - out; // ADD
            6'd4   : delta_int = val_mlt - out; // MLT
            6'd6   : delta_int = val_div - out; // DIV, read by QUO
            6'd8   : delta_int = val_mod - out; // MOD, read by REM
            6'd25  : delta_int = m_in2 - r_out; // I2F, int to float with acc
            6'd26  : delta_int = m_in1 - r_out; // I2F_M, int to float with mem
            6'd27  : delta_int = r_in2   - out; // F2I, float to int with acc
            6'd28  : delta_int = r_in1   - out; // F2I_M, float to int with mem
            default: delta_int = 0;
        endcase
    end
    // verilog_lint: waive-stop always-comb

`endif  // ---------------------------------------------------------------------

endmodule
