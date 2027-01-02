// ****************************************************************************
// Helper circuits ************************************************************
// ****************************************************************************

// Simulation-visibility guard: the mem/PC taps used for waveform viewing are
// compiled for Icarus (predefines __ICARUS__) and for Verilator when the user
// passes +define+YANC_TRACE, but never for synthesis. `ifdef has no OR,
// so fold both triggers into a single YANC_SIM_VIS macro (the `ifndef avoids a
// redefinition warning when several .sv files share the compilation unit).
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

// instruction memory ---------------------------------------------------------

module mem_instr #(
    parameter int NADDRE = 8,
    parameter int NBDATA = 12,
    // verilog_lint: waive explicit-parameter-storage-type (Yosys 0.66 refuses a string parameter)
    parameter FNAME = "instr.mif"
) (
    input  logic                      clk,
    input  logic                      ce,
    input  logic [$clog2(NADDRE)-1:0] addr,
    output logic [NBDATA        -1:0] data = '0
);

    logic [NBDATA-1:0] mem[NADDRE];

`ifdef YOSYS
    // Not read under Yosys. Yosys does read $readmemb, but read_verilog
    // without -defer runs it on the generic module with the default FNAME
    // and stops when that file is absent. With no contents and no write,
    // Yosys then removes the memory (its output becomes 0), so a Yosys count
    // must make mem_instr and mem_data black boxes, as regress.sh's
    // sapho_min-cells step does (issue #179, Yosys 0.66, 2026-12-19).
`else
    initial $readmemb(FNAME, mem);
`endif

    // always and not always_ff, here and in mem_data: the initial block writes
    // the memory too, and a variable of an always_ff can have no other writer.
    // A write that never happens (wr is 0): without it Quartus (23.1, measured
    // 2026-11-08 on sapho_all) warns that the ROM's data_a, waddr_a and we_a
    // have no driver, three warnings in every synthesis. The memory is the same
    // altsyncram, with the same area, either way (issue #35).
    logic wr;
    assign wr = 1'b0;

    always @(posedge clk)
        if (ce) begin
            data <= mem[addr];
            if (wr) mem[addr] <= 0;
        end

endmodule

// data memory ----------------------------------------------------------------

module mem_data #(
    parameter int NADDRE = 8,
    parameter int NBDATA = 32,
    // verilog_lint: waive explicit-parameter-storage-type (Yosys 0.66 refuses a string parameter)
    parameter FNAME = "data.mif"
) (
    input  logic                             clk,
    input  logic                             ce,
    input  logic                             wr,
    input  logic        [$clog2(NADDRE)-1:0] addr_rd,
    input  logic        [$clog2(NADDRE)-1:0] addr_wr,
    input  logic signed [NBDATA        -1:0] data_in,
    output logic signed [NBDATA        -1:0] data_out
);

    logic [NBDATA-1:0] mem[NADDRE];

`ifdef YOSYS
    // Not read under Yosys, for the reason given in mem_instr above.
`else
    initial $readmemb(FNAME, mem);
`endif

    always @(posedge clk)
        if (ce) begin
            if (wr) mem[addr_wr] <= data_in;
            data_out <= mem[addr_rd];
        end

endmodule

// The counted step (#CKSTEP N, #270, docs/design/counted-step.md) --------------
// The processor takes one step every N clocks: `ce` is 1 in the last clock of
// each step, and every register of the core and of the memories loads only
// then, so a path inside has N clocks. Outside, the pins do what they do
// without it: a pulse lasts one clock, a word is taken on the edge that ends
// the clock its request is up. These modules make the one from the other:
//   step_fast   the registers that run every clock: the count, the pulses of the pins
//   step_hold   what comes in, loaded once a step and still during it
//   step_req    the request of an input port, taken from the core in mid step
//   step_out    what goes out to the ports, a register loaded at the end of a step
// The names of the instances matter: the timing constraint asmcomp writes in
// <proc>.sv gives N clocks to the paths between core, minstr, mdata and hold,
// and N - 2 to those that end in rq. No register of `fast` is in it.

module step_fast #(
    parameter int N = 5,  // clocks a step, 3 or more
    parameter int NUBITS = 32,
    parameter int NLINK = 1,
    parameter logic [NLINK-1:0] NCADS = '0  // the links whose stream is caught: CDB on a _sync link
) (
    input  logic                    clk,
    input  logic                    rst,
    output logic                    ce = 1'b0,     // the last clock of the step
    output logic                    first = 1'b0,  // the first one
    output logic                    rq_ce = 1'b0,  // the clock the port's request is taken in
    input  logic                    req,           // the request, up for one clock
    input  logic [NUBITS      -1:0] in,
    output logic [NUBITS      -1:0] in_q = '0,     // the word it brought
    input  logic                    itr,
    output logic                    itr_p = 1'b0,  // a pulse that waits for the end of the step
    // a word of a stream comes in any clock and waits here for the end of the step
    input  logic [NLINK       -1:0] taqui,
    input  logic [NLINK*NUBITS-1:0] dado,
    input  logic [NLINK       -1:0] vld,
    input  logic [NLINK       -1:0] fim,
    output logic [NLINK       -1:0] taqui_h,
    output logic [NLINK*NUBITS-1:0] dado_h,
    output logic [NLINK       -1:0] vld_h,
    output logic [NLINK       -1:0] fim_h
);

    localparam int CW = $clog2(N);
    localparam logic [CW-1:0] LAST = CW'(N - 1);
    logic [CW-1:0] cnt = '0;

    // the reset starts the count again: the core takes the reset itself at the end
    // of the step after it (step_hold), however short the pulse
    always_ff @(posedge clk) begin
        if (rst) begin
            cnt <= 0;
            ce <= 1'b0;
            first <= 1'b0;
            rq_ce <= (N == 3);
        end else begin
            cnt   <= (ce) ? '0 : cnt + 1'b1;
            ce    <= (cnt == LAST - 1'b1);
            first <= ce;
            rq_ce <= (N == 3) ? ce : (cnt + 2'd3 == LAST);
        end
        if (req) in_q <= in;
        itr_p <= ~rst & ~ce & (itr | itr_p);
    end

    genvar k;  // not in the loop's head: Quartus 23.1 refuses it there
    generate
        for (k = 0; k < NLINK; k++) begin : g_lk
            if (NCADS[k]) begin : g_catch
                logic t = 1'b0, v = 1'b0, f = 1'b0;
                logic [NUBITS-1:0] w = '0;
                always_ff @(posedge clk) begin
                    t <= taqui[k];
                    v <= ~rst & (vld[k] | (v & ~ce));
                    if (ce | ~v) begin
                        w <= dado[k*NUBITS+:NUBITS];
                        f <= fim[k];
                    end
`ifdef YANC_SIM_VIS  // --------------------------------------------------------
                    if (!rst && v && vld[k] && !ce)
                        $display(
                            {
                                "Warning: at %0t a word of the stream of link %0d came ",
                                "less than a step after the one before and is lost: ",
                                "at #CKSTEP %0d the partner sends one every %0d clocks at most (#270)"
                            },
                            $time,
                            k,
                            N,
                            N
                        );
`endif  // ---------------------------------------------------------------------
                end
                assign taqui_h[k] = t;
                assign vld_h[k] = v;
                assign fim_h[k] = f;
                assign dado_h[k*NUBITS+:NUBITS] = w;
            end else begin : g_catch
                assign taqui_h[k] = taqui[k];
                assign vld_h[k] = 1'b0;
                // a block's last word, on any link: the partner keeps it still
                assign fim_h[k] = fim[k];
                assign dado_h[k*NUBITS+:NUBITS] = dado[k*NUBITS+:NUBITS];
            end
        end
    endgenerate

endmodule

module step_hold #(
    parameter int NUBITS = 32,
    parameter int NLINK = 1,
    parameter logic [NLINK-1:0] TOMS = '0,
    parameter logic [NLINK-1:0] CADS = '0,
    parameter logic [NLINK-1:0] LSYNC = '0,
    parameter bit HITR = 1'b0
) (
    input  logic                    clk,
    input  logic                    ce,
    input  logic                    rst,
    input  logic                    itr,
    input  logic [NLINK       -1:0] valeu,
    input  logic [NLINK       -1:0] taqui,
    input  logic [NLINK*NUBITS-1:0] dado,
    input  logic [NLINK       -1:0] vld,
    input  logic [NLINK       -1:0] fim,
    output logic                    rst_s = 1'b1,
    output logic                    itr_s,
    output logic [NLINK       -1:0] valeu_s,
    output logic [NLINK       -1:0] taqui_s,
    output logic [NLINK*NUBITS-1:0] dado_s,
    output logic [NLINK       -1:0] vld_s,
    output logic [NLINK       -1:0] fim_s
);

    // the reset, kept until a step takes it
    always_ff @(posedge clk)
        if (rst) rst_s <= 1'b1;
        else if (ce) rst_s <= 1'b0;

    generate
        if (HITR) begin : g_pin_itr
            logic r = 1'b0;
            always_ff @(posedge clk) if (ce) r <= itr;
            assign itr_s = r;
        end else begin : g_pin_itr
            assign itr_s = 1'b0;
        end
    endgenerate

    // A _sync link reads its partner's bit with no register, so it gets one here,
    // and the word that comes with it. The other links have two in the core, and
    // their partner keeps the word still.
    genvar k;
    generate
        for (k = 0; k < NLINK; k++) begin : g_lk
            if (LSYNC[k] && TOMS[k]) begin : g_t
                logic r = 1'b0;
                always_ff @(posedge clk) if (ce) r <= valeu[k];
                assign valeu_s[k] = r;
            end else begin : g_t
                assign valeu_s[k] = valeu[k];
            end
            if (LSYNC[k] && CADS[k]) begin : g_c
                logic r = 1'b0, v = 1'b0, f = 1'b0;
                logic [NUBITS-1:0] w = '0;
                always_ff @(posedge clk)
                    if (ce) begin
                        r <= taqui[k];
                        v <= vld[k];
                        f <= fim[k];
                        w <= dado[k*NUBITS+:NUBITS];
                    end
                assign taqui_s[k] = r;
                assign vld_s[k] = v;
                assign fim_s[k] = f;
                assign dado_s[k*NUBITS+:NUBITS] = w;
            end else begin : g_c
                assign taqui_s[k] = taqui[k];
                assign vld_s[k] = vld[k];
                assign fim_s[k] = fim[k];
                assign dado_s[k*NUBITS+:NUBITS] = dado[k*NUBITS+:NUBITS];
            end
        end
    endgenerate

endmodule

module step_req #(
    parameter int NBIOIN = 1
) (
    input logic clk,
    input logic rq_ce,
    input logic rst,
    input logic req,
    input logic [NBIOIN-1:0] addr,
    output logic req_q = 1'b0,
    output logic [NBIOIN-1:0] addr_q = '0
);

    always_ff @(posedge clk) begin
        req_q <= rq_ce & req & ~rst;
        if (rq_ce) addr_q <= addr;
    end
endmodule

module step_out #(
    parameter int NUBITS = 32,
    parameter int NBIOOU = 1
) (
    input logic clk,
    input logic ce,
    input logic rst,
    input logic en,
    input logic chg,
    input logic [NUBITS-1:0] word,
    input logic [NBIOOU-1:0] addr,
    output logic en_q = 1'b0,
    output logic chg_q = 1'b0,
    output logic [NUBITS-1:0] word_q = '0,
    output logic [NBIOOU-1:0] addr_q = '0
);

    always_ff @(posedge clk) begin
        en_q  <= ce & en & ~rst;
        chg_q <= ce & chg & ~rst;
        if (ce) begin
            word_q <= word;
            addr_q <= addr;
        end
    end
endmodule

// ****************************************************************************
// Main circuit ***************************************************************
// ****************************************************************************

// ONE default parameter set, shared by processor.sv, core.sv, ula.sv, asmcomp,
// cmmcomp and cppcomp (audit 1.7). It is cppcomp's set, because that is the one
// actually exercised: most C++ tests set no #pragma and run on it (112 of
// the 117 on 2026-12-17), while every C+- fixture sets the directives
// explicitly. The defaults only apply to
// a hand instantiation or a directive nobody wrote -- the generated <proc>.sv
// always passes all of them -- which is exactly why they used to drift apart
// unnoticed (this file said NUBITS 16 next to NBMANT 23 + NBEXPO 8, a format
// that does not add up).
//
//   NUBITS 32 = NBMANT 23 + NBEXPO 8 + 1     NUGAIN 128 (a power of two)
//   SDEPTH 128   DDEPTH 128   FFTSIZ 3       FROUND 0 (legacy datapath)
//
module processor #(
    // -------------------------------------------------------------------------
    // Pre-fixed parameters ----------------------------------------------------
    // -------------------------------------------------------------------------

    // Number of opcode bits (update the assembler accordingly, in eval.c)
    parameter int NBOPCO = 7,

    // -------------------------------------------------------------------------
    // Dynamically configured parameters ---------------------------------------
    // -------------------------------------------------------------------------

    // data flow
    parameter int ITRADD = 0,  // Interrupt address (PC jumps here while itr=1)
    // #TOAQUI marker address (cheguei is 1 while the address fetched is TOAQUIADDR)
    parameter int TOAQUIADDR = 0,

    // memories
    // verilog_lint: waive explicit-parameter-storage-type (Yosys 0.66 refuses a string parameter)
    parameter     IFILE  = "inst.mif",      // File containing the program to be run
    // verilog_lint: waive explicit-parameter-storage-type (Yosys 0.66 refuses a string parameter)
    parameter     DFILE  = "data.mif",      // File with the data-memory contents
    parameter int MDATAS = 64,              // Data-memory size
    parameter int MINSTS = 64,              // Instruction-memory size
    parameter int MDATAW = $clog2(MDATAS),  // Number of address bits for data memory
    parameter int MINSTW = $clog2(MINSTS),  // Number of address bits for instruction memory

    // links to partner processors (docs/design/toma-and-cade-links.md), set by asmcomp
    // from the program: link k is built only where its bit is set
    parameter int NLINK = 1,  // number of link slots (highest link number used + 1)
    parameter logic [NLINK-1:0] TOMS = 0,  // bit k: the program has TOM k
    parameter logic [NLINK-1:0] CADS = 0,  // bit k: the program has CAD k
    // bit k: link k's partner runs on my clock (_sync forms)
    parameter logic [NLINK-1:0] LSYNC = 0,

    // -------------------------------------------------------------------------
    // User-configured parameters ----------------------------------------------
    // -------------------------------------------------------------------------

    // data flow
    parameter int NUBITS = 32,  // Processor word width
    parameter int NBMANT = 23,  // Mantissa width (bits)
    parameter int NBEXPO = 8,   // Exponent width (bits)
    parameter int NBOPER = 9,   // Operand width (bits)

    // memories
    parameter int SDEPTH = 128,  // Instruction stack depth
    parameter int DDEPTH = 128,  // Data stack depth

    // input and output
    parameter int NBIOIN = 2,  // Number of input-port bits
    parameter int NBIOOU = 2,  // Number of output-port bits

    // arithmetic constants
    // norm() divisor (NRM/NRM_M): a power of two, asmcomp enforces it
    parameter logic signed [NUBITS-1:0] NUGAIN = 128,
    parameter int FFTSIZ = 3,  // ILI size for bit reversal
    // Float rounding level (#FROUND): 0 legacy, 1 truncation + saturation, 2 round to nearest even
    parameter int FROUND = 0,
    // Pipeline options (#PIPELN, #237, #240), added up: 1 short jump test and read index, 2
    // two-cycle MLT, 4 two-cycle normaliser; 0 today's core
    parameter int PIPELN = 0,
    parameter int CKSTEP = 1,  // clocks a step (#CKSTEP, #270): 1, or 3 and up

    // -------------------------------------------------------------------------
    // Resource-allocation parameters ------------------------------------------
    // -------------------------------------------------------------------------

    // implements memory read/write
    parameter int LOD   = 0,
    parameter int P_LOD = 0,

    parameter int LDI = 0,
    parameter int ILI = 0,

    parameter int SET   = 0,
    parameter int SET_P = 0,

    parameter int STI = 0,
    parameter int ISI = 0,

    // implements the data-stack interface
    parameter int PSH = 0,
    parameter int POP = 0,

    // implements I/O ports
    parameter int INN = 0,
    parameter int F_INN = 0,
    parameter int P_INN = 0,
    parameter int PF_INN = 0,
    parameter int OUT = 0,

    // implements jumps
    parameter int JIZ = 0,
    parameter int JNZ = 0,
    parameter int CAL = 0,

    // the links to partner processors (docs/design/toma-and-cade-links.md)
    parameter int TOM = 0,
    parameter int CAD = 0,

    // two-parameter arithmetic operations
    parameter int ADD = 0,
    parameter int S_ADD = 0,
    parameter int F_ADD = 0,
    parameter int SF_ADD = 0,

    parameter int MLT = 0,
    parameter int S_MLT = 0,
    parameter int F_MLT = 0,
    parameter int SF_MLT = 0,

    parameter int DIV = 0,
    parameter int S_DIV = 0,
    parameter int F_DIV = 0,
    parameter int SF_DIV = 0,

    parameter int MOD   = 0,
    parameter int S_MOD = 0,

    parameter int SGN = 0,
    parameter int S_SGN = 0,
    parameter int F_SGN = 0,
    parameter int SF_SGN = 0,

    // one-parameter arithmetic operations
    parameter int NEG = 0,
    parameter int NEG_M = 0,
    parameter int P_NEG_M = 0,
    parameter int F_NEG = 0,
    parameter int F_NEG_M = 0,
    parameter int PF_NEG_M = 0,

    parameter int ABS = 0,
    parameter int ABS_M = 0,
    parameter int P_ABS_M = 0,
    parameter int F_ABS = 0,
    parameter int F_ABS_M = 0,
    parameter int PF_ABS_M = 0,

    parameter int PST = 0,
    parameter int PST_M = 0,
    parameter int P_PST_M = 0,
    parameter int F_PST = 0,
    parameter int F_PST_M = 0,
    parameter int PF_PST_M = 0,

    parameter int NRM = 0,
    parameter int NRM_M = 0,
    parameter int P_NRM_M = 0,

    parameter int I2F = 0,
    parameter int I2F_M = 0,
    parameter int P_I2F_M = 0,

    parameter int F2I = 0,
    parameter int F2I_M = 0,
    parameter int P_F2I_M = 0,

    // two-parameter logical operations
    parameter int AND   = 0,
    parameter int S_AND = 0,
    parameter int ORR   = 0,
    parameter int S_ORR = 0,
    parameter int XOR   = 0,
    parameter int S_XOR = 0,

    // one-parameter logical operations
    parameter int INV = 0,
    parameter int INV_M = 0,
    parameter int P_INV_M = 0,

    // two-parameter conditional operations
    parameter int LAN   = 0,
    parameter int S_LAN = 0,
    parameter int LOR   = 0,
    parameter int S_LOR = 0,

    // one-parameter conditional operations
    parameter int LIN = 0,
    parameter int LIN_M = 0,
    parameter int P_LIN_M = 0,

    // comparison operations
    parameter int LES = 0,
    parameter int S_LES = 0,
    parameter int F_LES = 0,
    parameter int SF_LES = 0,

    parameter int GRE = 0,
    parameter int S_GRE = 0,
    parameter int F_GRE = 0,
    parameter int SF_GRE = 0,

    parameter int EQU   = 0,
    parameter int S_EQU = 0,

    // bit-shift operations
    parameter int SHL   = 0,
    parameter int S_SHL = 0,

    parameter int SHR   = 0,
    parameter int S_SHR = 0,

    parameter int SRS   = 0,
    parameter int S_SRS = 0,

    // in place
    parameter int INC   = 0,
    parameter int P_INC = 0,

    // the reads of a division's result (#113)
    parameter int QUO   = 0,
    parameter int REM   = 0,
    parameter int F_QUO = 0,

    // the high word of a product (#241)
    parameter int MLH   = 0,
    parameter int S_MLH = 0,

    // the bursts: an array to a port (#242) and a port into an array (#260),
    // a word a clock
    parameter int BOT = 0,
    parameter int BIN = 0,

    // the link bursts: an array to a partner (TMB) and from one (CDB) (#262)
    parameter int TMB = 0,
    parameter int CDB = 0,

    // special operations
    parameter int F_ROT   = 0,    // nearest power-of-two square-root approximation (with ACC)
    parameter int F_SU1   = 0,    // floating-point subtraction at input 1
    parameter int F_SU2   = 0,    // floating-point subtraction at input 2
    parameter int SF_SU1   = 0,    // floating-point subtraction at input 1 with stack
    parameter int SF_SU2   = 0,    // floating-point subtraction at input 2 with stack
    parameter int F_SCL   = 0,    // scale float by 2^k, k from memory
    parameter int SF_SCL   = 0,    // scale float by 2^k, k from stack
    parameter int XPO   = 0,    // base-2 exponent of float (acc) as int
    parameter int XPO_M   = 0     // base-2 exponent of float (memory) as int
) (
    input logic clk,
    input logic rst,
    input logic [NUBITS-1:0] io_in,
    output logic [NUBITS-1:0] io_out,
    output logic [NBIOIN-1:0] addr_in,
    output logic [NBIOOU-1:0] addr_out,
    output logic req_in,
    output logic out_en,
    input logic itr,
    output logic cheguei,
    output logic [NLINK       -1:0] toma,
    output logic [NLINK       -1:0] cade,  // the links to partner processors, one bit per link
    input logic [NLINK       -1:0] valeu,
    input logic [NLINK       -1:0] taqui,  // (docs/design/toma-and-cade-links.md)
    input logic [NLINK*NUBITS-1:0] cade_dado,  // link k at bits k*NUBITS
    output logic [NUBITS      -1:0] toma_dado,  // my offered value, the same for every link
    output logic toma_vld,  // the link bursts (#262): a stream word on toma_dado (_sync links)
    output logic toma_fim,  // the word offered is a block's last
    input logic [NLINK       -1:0] cade_vld,  // the partners' toma_vld, one per link
    // the partners' toma_fim, one per link
`ifdef YANC_SIM_VIS
    input logic [NLINK       -1:0] cade_fim,
    output logic mem_wr,
    output logic [MDATAW-1:0] mem_addr_wr,
    output logic [NUBITS-1:0] mem_data_wr,  // the word written, for the waveform's mirrors (#242)
    output logic [MINSTW-1:0] pc_sim_val
`else
    input logic [NLINK       -1:0] cade_fim
`endif
);

`ifndef YANC_SIM_VIS
    logic              mem_wr;
    logic [MDATAW-1:0] mem_addr_wr;
    logic [NUBITS-1:0] mem_data_wr;
`endif

    logic [MDATAW-1:0] mem_addr_rd;

    // core -----------------------------------------------------------------------

    logic [MINSTW-1:0] instr_addr;
    logic [NUBITS-1:0] mem_data_rd;  // the word the data memory gives

    // the output ports' data: the core's (the ALU output, or a burst's word, #242)
    logic [NUBITS-1:0] core_io_out;

    // the counted step (#CKSTEP, #270): the core's side of the pins --------------

    logic ce  /* verilator public_flat */;  // this clock ends a step (<proc>.sv's mirrors read it)
    logic c_rst, c_itr, c_req, c_out_en, c_cheguei, c_vld;
    logic [NUBITS      -1:0] c_in;
    logic [NBIOIN      -1:0] c_addr_in;
    logic [NBIOOU      -1:0] c_addr_out;
    logic [NLINK       -1:0] c_valeu, c_taqui, c_cade_vld, c_cade_fim;
    logic [NLINK*NUBITS-1:0] c_cade_dado;

    generate
        if (CKSTEP > 1) begin : g_stp
            logic first, rq_ce, itr_p;
            logic [NLINK       -1:0] taqui_h, vld_h, fim_h;
            logic [NLINK*NUBITS-1:0] dado_h;

            step_fast #(
                .N(CKSTEP),
                .NUBITS(NUBITS),
                .NLINK(NLINK),
                .NCADS((CDB != 0) ? (CADS & LSYNC) : '0)
            ) fast (
                .clk(clk),
                .rst(rst),
                .ce(ce),
                .first(first),
                .rq_ce(rq_ce),
                .req(req_in),
                .in(io_in),
                .in_q(c_in),
                .itr(itr),
                .itr_p(itr_p),
                .taqui(taqui),
                .dado(cade_dado),
                .vld(cade_vld),
                .fim(cade_fim),
                .taqui_h(taqui_h),
                .dado_h(dado_h),
                .vld_h(vld_h),
                .fim_h(fim_h)
            );

            step_hold #(
                .NUBITS(NUBITS),
                .NLINK (NLINK),
                .TOMS  (TOMS),
                .CADS  (CADS),
                .LSYNC (LSYNC),
                .HITR  (ITRADD > 0)
            ) hold (
                .clk(clk),
                .ce(ce),
                .rst(rst),
                .itr(itr | itr_p),
                .valeu(valeu),
                .taqui(taqui_h),
                .dado(dado_h),
                .vld(vld_h),
                .fim(fim_h),
                .rst_s(c_rst),
                .itr_s(c_itr),
                .valeu_s(c_valeu),
                .taqui_s(c_taqui),
                .dado_s(c_cade_dado),
                .vld_s(c_cade_vld),
                .fim_s(c_cade_fim)
            );

            step_req #(
                .NBIOIN(NBIOIN)
            ) rq (
                .clk(clk),
                .rq_ce(rq_ce),
                .rst(c_rst),
                .req(c_req),
                .addr(c_addr_in),
                .req_q(req_in),
                .addr_q(addr_in)
            );

            step_out #(
                .NUBITS(NUBITS),
                .NBIOOU(NBIOOU)
            ) oreg (
                .clk(clk),
                .ce(ce),
                .rst(c_rst),
                .en(c_out_en),
                .chg(c_cheguei),
                .word(core_io_out),
                .addr(c_addr_out),
                .en_q(out_en),
                .chg_q(cheguei),
                .word_q(io_out),
                .addr_q(addr_out)
            );

            // the word and its bit are registers of the core: one pulse a word
            assign toma_vld = c_vld & first;
        end else begin : g_stp
            assign ce          = 1'b1;
            assign c_rst       = rst;
            assign c_itr       = itr;
            assign c_in        = io_in;
            assign c_valeu     = valeu;
            assign c_taqui     = taqui;
            assign c_cade_dado = cade_dado;
            assign c_cade_vld  = cade_vld;
            assign c_cade_fim  = cade_fim;
            assign req_in      = c_req;
            assign addr_in     = c_addr_in;
            assign out_en      = c_out_en;
            assign addr_out    = c_addr_out;
            assign io_out      = core_io_out;
            assign cheguei     = c_cheguei;
            assign toma_vld    = c_vld;
        end
    endgenerate

    logic [NBOPCO+NBOPER-1:0] instr;

    core #(
        .NBOPCO    (NBOPCO),
        .NBOPER    (NBOPER),
        .ITRADD    (ITRADD),
        .TOAQUIADDR(TOAQUIADDR),
        .MDATAW    (MDATAW),
        .MINSTW    (MINSTW),
        .NUBITS    (NUBITS),
        .NBMANT    (NBMANT),
        .NBEXPO    (NBEXPO),
        .SDEPTH    (SDEPTH),
        .DDEPTH    (DDEPTH),
        .NBIOIN    (NBIOIN),
        .NBIOOU    (NBIOOU),
        .NUGAIN    (NUGAIN),
        .FFTSIZ    (FFTSIZ),
        .FROUND    (FROUND),
        .PIPELN    (PIPELN),
        .NLINK     (NLINK),
        .TOMS      (TOMS),
        .CADS      (CADS),
        .LSYNC     (LSYNC),
        .LOD       (LOD),
        .P_LOD     (P_LOD),
        .LDI       (LDI),
        .ILI       (ILI),
        .SET       (SET),
        .SET_P     (SET_P),
        .STI       (STI),
        .ISI       (ISI),
        .PSH       (PSH),
        .POP       (POP),
        .INN       (INN),
        .F_INN     (F_INN),
        .P_INN     (P_INN),
        .PF_INN    (PF_INN),
        .OUT       (OUT),
        .JIZ       (JIZ),
        .JNZ       (JNZ),
        .CAL       (CAL),
        .TOM       (TOM),
        .CAD       (CAD),
        .ADD       (ADD),
        .S_ADD     (S_ADD),
        .F_ADD     (F_ADD),
        .SF_ADD    (SF_ADD),
        .MLT       (MLT),
        .S_MLT     (S_MLT),
        .F_MLT     (F_MLT),
        .SF_MLT    (SF_MLT),
        .DIV       (DIV),
        .S_DIV     (S_DIV),
        .F_DIV     (F_DIV),
        .SF_DIV    (SF_DIV),
        .MOD       (MOD),
        .S_MOD     (S_MOD),
        .SGN       (SGN),
        .S_SGN     (S_SGN),
        .F_SGN     (F_SGN),
        .SF_SGN    (SF_SGN),
        .NEG       (NEG),
        .NEG_M     (NEG_M),
        .P_NEG_M   (P_NEG_M),
        .F_NEG     (F_NEG),
        .F_NEG_M   (F_NEG_M),
        .PF_NEG_M  (PF_NEG_M),
        .ABS       (ABS),
        .ABS_M     (ABS_M),
        .P_ABS_M   (P_ABS_M),
        .F_ABS     (F_ABS),
        .F_ABS_M   (F_ABS_M),
        .PF_ABS_M  (PF_ABS_M),
        .PST       (PST),
        .PST_M     (PST_M),
        .P_PST_M   (P_PST_M),
        .F_PST     (F_PST),
        .F_PST_M   (F_PST_M),
        .PF_PST_M  (PF_PST_M),
        .NRM       (NRM),
        .NRM_M     (NRM_M),
        .P_NRM_M   (P_NRM_M),
        .I2F       (I2F),
        .I2F_M     (I2F_M),
        .P_I2F_M   (P_I2F_M),
        .F2I       (F2I),
        .F2I_M     (F2I_M),
        .P_F2I_M   (P_F2I_M),
        .AND       (AND),
        .S_AND     (S_AND),
        .ORR       (ORR),
        .S_ORR     (S_ORR),
        .XOR       (XOR),
        .S_XOR     (S_XOR),
        .INV       (INV),
        .INV_M     (INV_M),
        .P_INV_M   (P_INV_M),
        .LAN       (LAN),
        .S_LAN     (S_LAN),
        .LOR       (LOR),
        .S_LOR     (S_LOR),
        .LIN       (LIN),
        .LIN_M     (LIN_M),
        .P_LIN_M   (P_LIN_M),
        .LES       (LES),
        .S_LES     (S_LES),
        .F_LES     (F_LES),
        .SF_LES    (SF_LES),
        .GRE       (GRE),
        .S_GRE     (S_GRE),
        .F_GRE     (F_GRE),
        .SF_GRE    (SF_GRE),
        .EQU       (EQU),
        .S_EQU     (S_EQU),
        .SHL       (SHL),
        .S_SHL     (S_SHL),
        .SHR       (SHR),
        .S_SHR     (S_SHR),
        .SRS       (SRS),
        .S_SRS     (S_SRS),
        .INC       (INC),
        .P_INC     (P_INC),
        .QUO       (QUO),
        .REM       (REM),
        .F_QUO     (F_QUO),
        .MLH       (MLH),
        .S_MLH     (S_MLH),
        .BOT       (BOT),
        .BIN       (BIN),
        .TMB       (TMB),
        .CDB       (CDB),
        .F_ROT     (F_ROT),
        .F_SU1     (F_SU1),
        .F_SU2     (F_SU2),
        .SF_SU1    (SF_SU1),
        .SF_SU2    (SF_SU2),
        .F_SCL     (F_SCL),
        .SF_SCL    (SF_SCL),
        .XPO       (XPO),
        .XPO_M     (XPO_M)
    ) core (
        .clk(clk),
        .ce(ce),
        .rst(c_rst),
        .instr(instr),
        .instr_addr(instr_addr),
        .mem_wr(mem_wr),
        .mem_addr_rd(mem_addr_rd),
        .mem_addr_wr(mem_addr_wr),
        .mem_data_rd(mem_data_rd),
        .mem_data_wr(mem_data_wr),
        .io_in(c_in),
        .addr_in(c_addr_in),
        .addr_out(c_addr_out),
        .req_in(c_req),
        .out_en(c_out_en),
        .io_out(core_io_out),
        .itr(c_itr),
        .cheguei(c_cheguei),
        .toma(toma),
        .cade(cade),
        .valeu(c_valeu),
        .taqui(c_taqui),
        .cade_dado(c_cade_dado),
        .toma_dado(toma_dado),
        .toma_vld(c_vld),
        .toma_fim(toma_fim),
        .cade_vld(c_cade_vld),
`ifdef YANC_SIM_VIS
        .cade_fim(c_cade_fim),
        .pc_sim_val(pc_sim_val)
`else
        .cade_fim(c_cade_fim)
`endif
    );

    // instruction memory ---------------------------------------------------------

    mem_instr #(
        .NADDRE(MINSTS),
        .NBDATA(NBOPCO + NBOPER),
        .FNAME (IFILE)
    ) minstr (
        .clk (clk),
        .ce  (ce),
        .addr(instr_addr),
        .data(instr)
    );

    // data memory ----------------------------------------------------------------

    mem_data #(
        .NADDRE(MDATAS),
        .NBDATA(NUBITS),
        .FNAME (DFILE)
    ) mdata (
        .clk(clk),
        .ce(ce),
        .wr(mem_wr),
        .addr_rd(mem_addr_rd),
        .addr_wr(mem_addr_wr),
        .data_in(mem_data_wr),
        .data_out(mem_data_rd)
    );

endmodule
