// ****************************************************************************
// Helper circuits ************************************************************
// ****************************************************************************

// Simulation-visibility guard: the mem/PC taps used for waveform viewing are
// compiled for Icarus (predefines __ICARUS__) and for Verilator when the user
// passes +define+YANC_TRACE, but never for synthesis. Verilog `ifdef has no OR,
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
    parameter NADDRE = 8,
    parameter NBDATA = 12,
    parameter FNAME  = "instr.mif"
) (
    input                           clk,
    ce,
    input      [$clog2(NADDRE)-1:0] addr,
    output reg [NBDATA        -1:0] data = 0
);

    reg [NBDATA-1:0] mem[0:NADDRE-1];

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

    // A write that never happens (wr is 0): without it Quartus (23.1, measured
    // 2026-11-08 on sapho_all) warns that the ROM's data_a, waddr_a and we_a
    // have no driver, three warnings in every synthesis. The memory is the same
    // altsyncram, with the same area, either way (issue #35).
    wire wr = 0;

    always @(posedge clk)
        if (ce) begin
            data <= mem[addr];
            if (wr) mem[addr] <= 0;
        end

endmodule

// data memory ----------------------------------------------------------------

module mem_data #(
    parameter NADDRE = 8,
    parameter NBDATA = 32,
    parameter FNAME  = "data.mif"
) (
    input                                  clk,
    ce,
    input                                  wr,
    input             [$clog2(NADDRE)-1:0] addr_rd,
    addr_wr,
    input  signed     [NBDATA        -1:0] data_in,
    output reg signed [NBDATA        -1:0] data_out
);

    reg [NBDATA-1:0] mem[0:NADDRE-1];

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
    parameter N      = 5,    // clocks a step, 3 or more
    parameter NUBITS = 32,
    parameter NLINK  = 1,
    parameter NCADS  = 1'b0  // the links whose stream is caught: CDB on a _sync link
) (
    input                         clk,
    rst,
    output reg                    ce,       // the last clock of the step
    output reg                    first,    // the first one
    output reg                    rq_ce,    // the clock the port's request is taken in
    input                         req,      // the request, up for one clock
    input      [NUBITS      -1:0] in,
    output reg [NUBITS      -1:0] in_q,     // the word it brought
    input                         itr,
    output reg                    itr_p,    // a pulse that waits for the end of the step
    // a word of a stream comes in any clock and waits here for the end of the step
    input      [NLINK       -1:0] taqui,
    input      [NLINK*NUBITS-1:0] dado,
    input      [NLINK       -1:0] vld,
    fim,
    output     [NLINK       -1:0] taqui_h,
    output     [NLINK*NUBITS-1:0] dado_h,
    output     [NLINK       -1:0] vld_h,
    fim_h
);

    localparam          CW   = $clog2(N);
    localparam [CW-1:0] LAST = N - 1;
    reg [CW-1:0] cnt;
    initial begin
        cnt = 0;
        ce = 1'b0;
        first = 1'b0;
        rq_ce = 1'b0;
        in_q = 0;
        itr_p = 1'b0;
    end

    // the reset starts the count again: the core takes the reset itself at the end
    // of the step after it (step_hold), however short the pulse
    always @(posedge clk) begin
        if (rst) begin
            cnt <= 0;
            ce <= 1'b0;
            first <= 1'b0;
            rq_ce <= (N == 3);
        end else begin
            cnt   <= (ce) ? {CW{1'b0}} : cnt + 1'b1;
            ce    <= (cnt == LAST - 1'b1);
            first <= ce;
            rq_ce <= (N == 3) ? ce : (cnt + 2'd3 == LAST);
        end
        if (req) in_q <= in;
        itr_p <= ~rst & ~ce & (itr | itr_p);
    end

    genvar k;
    generate
        for (k = 0; k < NLINK; k = k + 1) begin : lk
            if (NCADS[k]) begin : catch
                reg t = 1'b0, v = 1'b0, f = 1'b0;
                reg [NUBITS-1:0] w = 0;
                always @(posedge clk) begin
                    t <= taqui[k];
                    v <= ~rst & (vld[k] | (v & ~ce));
                    if (ce | ~v) begin
                        w <= dado[k*NUBITS+:NUBITS];
                        f <= fim[k];
                    end
`ifdef YANC_SIM_VIS  // --------------------------------------------------------
                    if (!rst && v && vld[k] && !ce)
                        $display(
                            "Warning: at %0t a word of the stream of link %0d came less than a step after the one before and is lost: at #CKSTEP %0d the partner sends one every %0d clocks at most (#270)",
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
            end else begin : catch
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
    parameter NUBITS = 32,
    parameter NLINK  = 1,
    parameter TOMS   = 1'b0,
    parameter CADS   = 1'b0,
    parameter LSYNC  = 1'b0,
    parameter HITR   = 0
) (
    input                         clk,
    ce,
    rst,
    itr,
    input      [NLINK       -1:0] valeu,
    taqui,
    input      [NLINK*NUBITS-1:0] dado,
    input      [NLINK       -1:0] vld,
    fim,
    output reg                    rst_s,
    output                        itr_s,
    output     [NLINK       -1:0] valeu_s,
    taqui_s,
    output     [NLINK*NUBITS-1:0] dado_s,
    output     [NLINK       -1:0] vld_s,
    fim_s
);

    // the reset, kept until a step takes it
    initial rst_s = 1'b1;
    always @(posedge clk)
        if (rst) rst_s <= 1'b1;
        else if (ce) rst_s <= 1'b0;

    generate
        if (HITR != 0) begin : pin_itr
            reg r = 1'b0;
            always @(posedge clk) if (ce) r <= itr;
            assign itr_s = r;
        end else begin : pin_itr
            assign itr_s = 1'b0;
        end
    endgenerate

    // A _sync link reads its partner's bit with no register, so it gets one here,
    // and the word that comes with it. The other links have two in the core, and
    // their partner keeps the word still.
    genvar k;
    generate
        for (k = 0; k < NLINK; k = k + 1) begin : lk
            if (LSYNC[k] && TOMS[k]) begin : t
                reg r = 1'b0;
                always @(posedge clk) if (ce) r <= valeu[k];
                assign valeu_s[k] = r;
            end else begin : t
                assign valeu_s[k] = valeu[k];
            end
            if (LSYNC[k] && CADS[k]) begin : c
                reg r = 1'b0, v = 1'b0, f = 1'b0;
                reg [NUBITS-1:0] w = 0;
                always @(posedge clk)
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
            end else begin : c
                assign taqui_s[k] = taqui[k];
                assign vld_s[k] = vld[k];
                assign fim_s[k] = fim[k];
                assign dado_s[k*NUBITS+:NUBITS] = dado[k*NUBITS+:NUBITS];
            end
        end
    endgenerate

endmodule

module step_req #(
    parameter NBIOIN = 1
) (
    input                   clk,
    rq_ce,
    rst,
    input                   req,
    input      [NBIOIN-1:0] addr,
    output reg              req_q,
    output reg [NBIOIN-1:0] addr_q
);
    initial begin
        req_q  = 1'b0;
        addr_q = 0;
    end
    always @(posedge clk) begin
        req_q <= rq_ce & req & ~rst;
        if (rq_ce) addr_q <= addr;
    end
endmodule

module step_out #(
    parameter NUBITS = 32,
    parameter NBIOOU = 1
) (
    input                   clk,
    ce,
    rst,
    input                   en,
    chg,
    input      [NUBITS-1:0] word,
    input      [NBIOOU-1:0] addr,
    output reg              en_q,
    chg_q,
    output reg [NUBITS-1:0] word_q,
    output reg [NBIOOU-1:0] addr_q
);
    initial begin
        en_q   = 1'b0;
        chg_q  = 1'b0;
        word_q = 0;
        addr_q = 0;
    end
    always @(posedge clk) begin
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

    parameter NBOPCO = 7,  // Number of opcode bits (update the assembler accordingly, in eval.c)

    // -------------------------------------------------------------------------
    // Dynamically configured parameters ---------------------------------------
    // -------------------------------------------------------------------------

    // data flow
    parameter ITRADD = 0,  // Interrupt address (PC jumps here while itr=1)
    // #TOAQUI marker address (cheguei is 1 while the address fetched is TOAQUIADDR)
    parameter TOAQUIADDR = 0,

    // memories
    parameter IFILE  = "inst.mif",      // File containing the program to be run
    parameter DFILE  = "data.mif",      // File with the data-memory contents
    parameter MDATAS = 64,              // Data-memory size
    parameter MINSTS = 64,              // Instruction-memory size
    parameter MDATAW = $clog2(MDATAS),  // Number of address bits for data memory
    parameter MINSTW = $clog2(MINSTS),  // Number of address bits for instruction memory

    // links to partner processors (docs/design/toma-and-cade-links.md), set by asmcomp
    // from the program: link k is built only where its bit is set
    parameter             NLINK = 1,  // number of link slots (highest link number used + 1)
    parameter [NLINK-1:0] TOMS  = 0,  // bit k: the program has TOM k
    parameter [NLINK-1:0] CADS  = 0,  // bit k: the program has CAD k
    parameter [NLINK-1:0] LSYNC = 0,  // bit k: link k's partner runs on my clock (_sync forms)

    // -------------------------------------------------------------------------
    // User-configured parameters ----------------------------------------------
    // -------------------------------------------------------------------------

    // data flow
    parameter NUBITS = 32,  // Processor word width
    parameter NBMANT = 23,  // Mantissa width (bits)
    parameter NBEXPO = 8,   // Exponent width (bits)
    parameter NBOPER = 9,   // Operand width (bits)

    // memories
    parameter SDEPTH = 128,  // Instruction stack depth
    parameter DDEPTH = 128,  // Data stack depth

    // input and output
    parameter NBIOIN = 2,  // Number of input-port bits
    parameter NBIOOU = 2,  // Number of output-port bits

    // arithmetic constants
    // norm() divisor (NRM/NRM_M): a power of two, asmcomp enforces it
    parameter signed [NUBITS-1:0] NUGAIN = 128,
    parameter FFTSIZ = 3,  // ILI size for bit reversal
    // Float rounding level (#FROUND): 0 legacy, 1 truncation + saturation, 2 round to nearest even
    parameter FROUND = 0,
    // Pipeline options (#PIPELN, #237, #240), added up: 1 short jump test and read index, 2
    // two-cycle MLT, 4 two-cycle normaliser; 0 today's core
    parameter PIPELN = 0,
    parameter CKSTEP = 1,  // clocks a step (#CKSTEP, #270): 1, or 3 and up

    // -------------------------------------------------------------------------
    // Resource-allocation parameters ------------------------------------------
    // -------------------------------------------------------------------------

    // implements memory read/write
    parameter LOD   = 0,
    parameter P_LOD = 0,

    parameter LDI = 0,
    parameter ILI = 0,

    parameter SET   = 0,
    parameter SET_P = 0,

    parameter STI = 0,
    parameter ISI = 0,

    // implements the data-stack interface
    parameter PSH = 0,
    parameter POP = 0,

    // implements I/O ports
    parameter    INN   = 0,
    parameter  F_INN   = 0,
    parameter  P_INN   = 0,
    parameter PF_INN   = 0,
    parameter    OUT   = 0,

    // implements jumps
    parameter JIZ = 0,
    parameter JNZ = 0,
    parameter CAL = 0,

    // the links to partner processors (docs/design/toma-and-cade-links.md)
    parameter TOM = 0,
    parameter CAD = 0,

    // two-parameter arithmetic operations
    parameter    ADD   = 0,
    parameter  S_ADD   = 0,
    parameter  F_ADD   = 0,
    parameter SF_ADD   = 0,

    parameter    MLT   = 0,
    parameter  S_MLT   = 0,
    parameter  F_MLT   = 0,
    parameter SF_MLT   = 0,

    parameter    DIV   = 0,
    parameter  S_DIV   = 0,
    parameter  F_DIV   = 0,
    parameter SF_DIV   = 0,

    parameter MOD   = 0,
    parameter S_MOD = 0,

    parameter    SGN   = 0,
    parameter  S_SGN   = 0,
    parameter  F_SGN   = 0,
    parameter SF_SGN   = 0,

    // one-parameter arithmetic operations
    parameter    NEG   = 0,
    parameter    NEG_M = 0,
    parameter  P_NEG_M = 0,
    parameter  F_NEG   = 0,
    parameter  F_NEG_M = 0,
    parameter PF_NEG_M = 0,

    parameter    ABS   = 0,
    parameter    ABS_M = 0,
    parameter  P_ABS_M = 0,
    parameter  F_ABS   = 0,
    parameter  F_ABS_M = 0,
    parameter PF_ABS_M = 0,

    parameter    PST   = 0,
    parameter    PST_M = 0,
    parameter  P_PST_M = 0,
    parameter  F_PST   = 0,
    parameter  F_PST_M = 0,
    parameter PF_PST_M = 0,

    parameter    NRM   = 0,
    parameter    NRM_M = 0,
    parameter  P_NRM_M = 0,

    parameter    I2F   = 0,
    parameter    I2F_M = 0,
    parameter  P_I2F_M = 0,

    parameter    F2I   = 0,
    parameter    F2I_M = 0,
    parameter  P_F2I_M = 0,

    // two-parameter logical operations
    parameter AND   = 0,
    parameter S_AND = 0,
    parameter ORR   = 0,
    parameter S_ORR = 0,
    parameter XOR   = 0,
    parameter S_XOR = 0,

    // one-parameter logical operations
    parameter    INV   = 0,
    parameter    INV_M = 0,
    parameter  P_INV_M = 0,

    // two-parameter conditional operations
    parameter LAN   = 0,
    parameter S_LAN = 0,
    parameter LOR   = 0,
    parameter S_LOR = 0,

    // one-parameter conditional operations
    parameter    LIN   = 0,
    parameter    LIN_M = 0,
    parameter  P_LIN_M = 0,

    // comparison operations
    parameter    LES   = 0,
    parameter  S_LES   = 0,
    parameter  F_LES   = 0,
    parameter SF_LES   = 0,

    parameter    GRE   = 0,
    parameter  S_GRE   = 0,
    parameter  F_GRE   = 0,
    parameter SF_GRE   = 0,

    parameter EQU   = 0,
    parameter S_EQU = 0,

    // bit-shift operations
    parameter SHL   = 0,
    parameter S_SHL = 0,

    parameter SHR   = 0,
    parameter S_SHR = 0,

    parameter SRS   = 0,
    parameter S_SRS = 0,

    // in place
    parameter INC   = 0,
    parameter P_INC = 0,

    // the reads of a division's result (#113)
    parameter QUO   = 0,
    parameter REM   = 0,
    parameter F_QUO = 0,

    // the high word of a product (#241)
    parameter MLH   = 0,
    parameter S_MLH = 0,

    // the bursts: an array to a port (#242) and a port into an array (#260),
    // a word a clock
    parameter BOT = 0,
    parameter BIN = 0,

    // the link bursts: an array to a partner (TMB) and from one (CDB) (#262)
    parameter TMB = 0,
    parameter CDB = 0,

    // special operations
    parameter  F_ROT   = 0,    // nearest power-of-two square-root approximation (with ACC)
    parameter  F_SU1   = 0,    // floating-point subtraction at input 1
    parameter  F_SU2   = 0,    // floating-point subtraction at input 2
    parameter SF_SU1   = 0,    // floating-point subtraction at input 1 with stack
    parameter SF_SU2   = 0,    // floating-point subtraction at input 2 with stack
    parameter  F_SCL   = 0,    // scale float by 2^k, k from memory
    parameter SF_SCL   = 0,    // scale float by 2^k, k from stack
    parameter    XPO   = 0,    // base-2 exponent of float (acc) as int
    parameter  XPO_M   = 0     // base-2 exponent of float (memory) as int
) (
    input clk,
    rst,
    input [NUBITS-1:0] io_in,
    output [NUBITS-1:0] io_out,
    output [NBIOIN-1:0] addr_in,
    output [NBIOOU-1:0] addr_out,
    output req_in,
    out_en,
    input itr,
    output cheguei,
    output [NLINK       -1:0] toma,
    cade,  // the links to partner processors, one bit per link
    input [NLINK       -1:0] valeu,
    taqui,  // (docs/design/toma-and-cade-links.md)
    input [NLINK*NUBITS-1:0] cade_dado,  // link k at bits k*NUBITS
    output [NUBITS      -1:0] toma_dado,  // my offered value, the same for every link
    output toma_vld,  // the link bursts (#262): a stream word on toma_dado (_sync links)
    output toma_fim,  // the word offered is a block's last
    input [NLINK       -1:0] cade_vld,  // the partners' toma_vld, one per link
    // the partners' toma_fim, one per link
`ifdef YANC_SIM_VIS
    input [NLINK       -1:0] cade_fim,
    output mem_wr,
    output [MDATAW-1:0] mem_addr_wr,
    output [NUBITS-1:0] mem_data_wr,  // the word written, for the waveform's mirrors (#242)
    output [MINSTW-1:0] pc_sim_val
`else
    input [NLINK       -1:0] cade_fim
`endif
);

`ifndef YANC_SIM_VIS
    wire              mem_wr;
    wire [MDATAW-1:0] mem_addr_wr;
    wire [NUBITS-1:0] mem_data_wr;
`endif

    wire [MDATAW-1:0] mem_addr_rd;

    // core -----------------------------------------------------------------------

    wire [MINSTW-1:0] instr_addr;
    wire [NUBITS-1:0] mem_data_rd;  // the word the data memory gives

    // the output ports' data: the core's (the ALU output, or a burst's word, #242)
    wire [NUBITS-1:0] core_io_out;

    // the counted step (#CKSTEP, #270): the core's side of the pins --------------

    wire ce  /* verilator public_flat */;  // this clock ends a step (<proc>.sv's mirrors read it)
    wire c_rst, c_itr, c_req, c_out_en, c_cheguei, c_vld;
    wire [NUBITS      -1:0] c_in;
    wire [NBIOIN      -1:0] c_addr_in;
    wire [NBIOOU      -1:0] c_addr_out;
    wire [NLINK       -1:0] c_valeu, c_taqui, c_cade_vld, c_cade_fim;
    wire [NLINK*NUBITS-1:0] c_cade_dado;

    generate
        if (CKSTEP > 1) begin : stp
            wire first, rq_ce, itr_p;
            wire [NLINK       -1:0] taqui_h, vld_h, fim_h;
            wire [NLINK*NUBITS-1:0] dado_h;

            step_fast #(
                .N(CKSTEP),
                .NUBITS(NUBITS),
                .NLINK(NLINK),
                .NCADS((CDB != 0) ? (CADS & LSYNC) : {NLINK{1'b0}})
            ) fast (
                clk,
                rst,
                ce,
                first,
                rq_ce,
                req_in,
                io_in,
                c_in,
                itr,
                itr_p,
                taqui,
                cade_dado,
                cade_vld,
                cade_fim,
                taqui_h,
                dado_h,
                vld_h,
                fim_h
            );

            step_hold #(
                .NUBITS(NUBITS),
                .NLINK (NLINK),
                .TOMS  (TOMS),
                .CADS  (CADS),
                .LSYNC (LSYNC),
                .HITR  (ITRADD > 0)
            ) hold (
                clk,
                ce,
                rst,
                itr | itr_p,
                valeu,
                taqui_h,
                dado_h,
                vld_h,
                fim_h,
                c_rst,
                c_itr,
                c_valeu,
                c_taqui,
                c_cade_dado,
                c_cade_vld,
                c_cade_fim
            );

            step_req #(NBIOIN) rq (
                clk,
                rq_ce,
                c_rst,
                c_req,
                c_addr_in,
                req_in,
                addr_in
            );

            step_out #(NUBITS, NBIOOU) oreg (
                clk,
                ce,
                c_rst,
                c_out_en,
                c_cheguei,
                core_io_out,
                c_addr_out,
                out_en,
                cheguei,
                io_out,
                addr_out
            );

            // the word and its bit are registers of the core: one pulse a word
            assign toma_vld = c_vld & first;
        end else begin : stp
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

    wire [NBOPCO+NBOPER-1:0] instr;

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
        clk,
        ce,
        c_rst,
        instr,
        instr_addr,
        mem_wr,
        mem_addr_rd,
        mem_addr_wr,
        mem_data_rd,
        mem_data_wr,
        c_in,
        c_addr_in,
        c_addr_out,
        c_req,
        c_out_en,
        core_io_out,
        c_itr,
        c_cheguei,
        toma,
        cade,
        c_valeu,
        c_taqui,
        c_cade_dado,
        toma_dado,
        c_vld,
        toma_fim,
        c_cade_vld,
`ifdef YANC_SIM_VIS
        c_cade_fim,
        pc_sim_val
`else
        c_cade_fim
`endif
    );

    // instruction memory ---------------------------------------------------------

    mem_instr #(
        .NADDRE(MINSTS),
        .NBDATA(NBOPCO + NBOPER),
        .FNAME (IFILE)
    ) minstr (
        clk,
        ce,
        instr_addr,
        instr
    );

    // data memory ----------------------------------------------------------------

    mem_data #(
        .NADDRE(MDATAS),
        .NBDATA(NUBITS),
        .FNAME (DFILE)
    ) mdata (
        clk,
        ce,
        mem_wr,
        mem_addr_rd,
        mem_addr_wr,
        mem_data_wr,
        mem_data_rd
    );

endmodule
