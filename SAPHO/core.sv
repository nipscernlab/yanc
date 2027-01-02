// ****************************************************************************
// Helper circuits ************************************************************
// ****************************************************************************

// Simulation-visibility guard: the program-counter tap (pc_sim_val) feeds the
// waveform harness in the generated <proc>.sv. It is compiled for Icarus
// (predefines __ICARUS__) and for Verilator when the user passes
// +define+YANC_TRACE, but never for synthesis. The stack's flags further down
// (fl_overflow and fl_max, registers that keep the worst case seen) are gated
// the same way (YANC_SIM_VIS), so they ride along with the harness; ula.sv
// gates its rounding-error block with its own copy of this guard.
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

// program counter ------------------------------------------------------------

module pc #(
    parameter int NBITS = 8
) (
    input  logic             clk,
    input  logic             ce,
    input  logic             rst,
    input  logic [NBITS-1:0] data,       // the address fetched this cycle
`ifdef YANC_SIM_VIS
    output logic [NBITS-1:0] addr = '0,
    output logic [NBITS-1:0] sim
`else
    output logic [NBITS-1:0] addr = '0
`endif
);

    wire [NBITS-1:0] um = 1'b1;  // zero-extended; {{NBITS-1{..}}, ..} was a zero-width
                                 // replication for a 2-word program (#167), as in stack
    // The next address is the one fetched now + 1. It used to be computed again
    // here, from a load flag and a value of its own (instr_fetch's pc_lval),
    // a second copy of the fetch's choice that always gave the same address
    // (#169): no jump, the PC itself; a jump, CAL or a waiting TOM/CAD, its
    // target; RET, the stack's top; an interrupt, ITRADD.

    // synchronous reset: FPGA-friendly (maps to the FF's dedicated sync clear, no
    // recovery/removal timing on the reset net)
    always_ff @(posedge clk)
        if (ce) begin
            if (rst) addr <= 0;
            else addr <= data + um;
        end

`ifdef YANC_SIM_VIS  // --------------------------------------------------------
    assign sim = data;
`endif  // ---------------------------------------------------------------------

endmodule

// instruction prefetch -------------------------------------------------------

module prefetch #(
    parameter int MINSTW = 8,
    parameter int NBOPCO = 7,
    parameter int NBOPER = 9,
    parameter logic [MINSTW-1:0] ITRADD = 0,
    parameter int CAL    = 0,
    parameter int JIZ    = 0,
    parameter int JNZ    = 0,
    parameter int TOM    = 0,
    parameter int CAD    = 0,
    parameter int BOT    = 0,
    parameter int BIN    = 0,
    parameter int TMB    = 0,
    parameter int CDB    = 0
) (
    input logic rst,
    input logic tom_go,  // the partner took my value (TOM may go on)
    input logic cad_go,  // the partner offers a value (CAD may go on)
    // the burst ends this cycle (BOT, BIN, TMB or CDB may go on, #242, #260, #262)
    input logic burst_go,
    input logic [MINSTW       -1:0]
        self_addr,  // address of the instruction now decoded (TOM/CAD wait)
    output logic pc_self,  // TOM/CAD waits: fetch self_addr again
    input logic [MINSTW       -1:0] pc_instr,
    output logic [NBOPCO       -1:0] opcode,
    output logic [NBOPER       -1:0] operand,
    input logic [NBOPCO+NBOPER-1:0] mem_instr,
    output logic [MINSTW       -1:0] instr_addr,
    input logic acc_nz,
    output logic isp_push,
    output logic isp_pop,
    input logic itr
);

    // flow-control opcodes, as numbered in Compilers/common/isa.tsv (check_isa.py
    // holds them to the table)
    localparam logic [NBOPCO-1:0] OpJmp = 16, OpJiz = 17, OpJnz = 18, OpCal = 19;
    localparam logic [NBOPCO-1:0] OpRet = 20, OpTom = 21, OpCad = 22;
    localparam logic [NBOPCO-1:0] OpBot = 116, OpBin = 117, OpTmb = 118, OpCdb = 119;

    logic wJMP;
    logic wJMPZ;

    // the conditional jumps test the same bit, acc_nz (the acc is not zero): JIZ
    // jumps when it is clear, JNZ when it is set. Each is there only when the
    // program uses it.
    logic wJIZ, wJNZ;
    generate
        if (JIZ != 0) begin : g_jiz_sel
            assign wJIZ = (opcode == OpJiz) & ~acc_nz;
        end else begin : g_jiz_sel
            assign wJIZ = 1'b0;
        end
    endgenerate
    generate
        if (JNZ != 0) begin : g_jnz_sel
            assign wJNZ = (opcode == OpJnz) & acc_nz;
        end else begin : g_jnz_sel
            assign wJNZ = 1'b0;
        end
    endgenerate

    assign wJMPZ = (opcode == OpJmp) | wJIZ | wJNZ;

    // toma / cade (docs/design/toma-and-cade.md): a jump to itself until the partner's
    // bit lets it through. The target is not the operand (free for the link
    // number, docs/design/toma-and-cade-links.md): instr_fetch keeps the address of the
    // instruction now decoded (self_addr) and the fetch takes it again.
    logic wTOM, wCAD;
    generate
        if (TOM != 0) begin : g_tom_sel
            assign wTOM = (opcode == OpTom) & ~tom_go;
        end else begin : g_tom_sel
            assign wTOM = 1'b0;
        end
    endgenerate
    generate
        if (CAD != 0) begin : g_cad_sel
            assign wCAD = (opcode == OpCad) & ~cad_go;
        end else begin : g_cad_sel
            assign wCAD = 1'b0;
        end
    endgenerate

    // the bursts (#242, #260, #262, docs/design/burst.md sections 8, 10 and 11)
    // wait in place the same way, until their controller (core) says the burst
    // ends; each opcode is compared only with its instruction in the program
    // (a generate, not the expression alone: without a burst Yosys left one
    // LUT4 of the folded expression in sapho_min, Tests/sapho_min/cells.txt)
    logic wBRS;
    generate
        if (BOT != 0 || BIN != 0 || TMB != 0 || CDB != 0) begin : g_brs_sel
            assign wBRS = ((BOT != 0 && opcode == OpBot) || (BIN != 0 && opcode == OpBin) ||
                   (TMB != 0 && opcode == OpTmb) || (CDB != 0 && opcode == OpCdb)) & ~burst_go;
        end else begin : g_brs_sel
            assign wBRS = 1'b0;
        end
    endgenerate

    assign pc_self = wTOM | wCAD | wBRS;
    assign wJMP    = wJMPZ | pc_self;

    logic pc_load;

    generate
        if (CAL != 0) begin : g_call_ctrl

            wire wCAL = (opcode == OpCal);
            wire wRET = (opcode == OpRet);

            assign pc_load  = wJMP | wCAL | wRET;
            assign isp_push = wCAL;
            assign isp_pop  = wRET;

        end else begin : g_call_ctrl

            assign pc_load  = wJMP;
            assign isp_push = 1'b0;  // no CAL: no instruction stack reads them
            assign isp_pop  = 1'b0;

        end
    endgenerate

    assign opcode  = mem_instr[NBOPCO+NBOPER-1:NBOPER];
    assign operand = mem_instr[NBOPER-1:0];

    // the jump target: the operand, or self_addr when TOM/CAD or a burst waits
    // (only with TOM, CAD or a burst in the program)
    logic [MINSTW-1:0] jmp_addr;
    generate
        if (TOM != 0 || CAD != 0 || BOT != 0 || BIN != 0 || TMB != 0 || CDB != 0) begin : g_jmp_tgt
            assign jmp_addr = (pc_self) ? self_addr : operand[MINSTW-1:0];
        end else begin : g_jmp_tgt
            assign jmp_addr = operand[MINSTW-1:0];
        end
    endgenerate

    // During rst the fetch address is 0, not the PC: instruction memory reads
    // synchronously, so the word fetched on the reset edge is the first one
    // executed afterwards. Fetching at the old PC let a JMP / JIZ / CAL sitting
    // there run right after a mid-run reset and send the program back where it
    // was. At boot the PC is already 0, so this makes every reset a boot.
    generate
        if (ITRADD > 0) begin : g_itr_fetch

            assign instr_addr = (rst) ? '0 : (itr) ? ITRADD : (pc_load) ? jmp_addr : pc_instr;

        end else begin : g_itr_fetch

            assign instr_addr = (rst) ? '0 : (pc_load) ? jmp_addr : pc_instr;

        end
    endgenerate

endmodule

// stack: the instruction (return-address) stack and the data stack ---------

module stack #(
    parameter int NADDR = 7,
    parameter int DEPTH = 3,
    parameter int NBITS = 8,
    parameter bit SYNC  = 1'b0  // 1: the top comes from a register (#170)
) (
    input logic clk,
    input logic ce,
    input logic rst,
    input logic push,
    input logic pop,
    input logic [NBITS-1:0] in,
    output logic [NBITS-1:0] out
);

    // Constants

    // (a 1-bit pointer made {NADDR-1{..}} a zero replication, which Vivado
    // flags and stricter tools refuse; 1'b1 is zero-extended to NADDR bits)
    wire [NADDR-1:0] um = 1'b1;

    // Memory

    logic [NBITS-1:0] mem[DEPTH];

    // Stack Pointer

    logic [NADDR-1:0] pointer = '0;  // ideal for monitoring
    wire [NADDR-1:0] pmaisum = pointer + um;
    wire [NADDR-1:0] pmenoum = pointer - um;

    always_ff @(posedge clk)
        if (ce) begin  // synchronous reset (FPGA-friendly)
            if (rst) pointer <= '0;
            else if (push) pointer <= pmaisum;
            else if (pop) pointer <= pmenoum;
        end

    // Stack interface

    always_ff @(posedge clk) if (ce) if (push) mem[pointer] <= in;

    // The top, mem[pointer - 1]. Without SYNC it is read as the memory holds it,
    // asynchronously, which no block RAM does: on a family without LUT RAM
    // (Cyclone IV, MAX 10) the stack is then DEPTH x NBITS flip-flops and a mux.
    // With SYNC the top is read at the clock edge before, at the address the
    // pointer is about to take, so it is a register in the cycle it is used, as
    // the asynchronous read was: after a push the top is the word pushed, which
    // takes the bypass (the memory writes it on that same edge); after a pop it is
    // mem[pointer - 2]; otherwise mem[pointer - 1], which that edge does not write.
    // The read and the write of one edge never meet on one address but in a push,
    // whose read the bypass replaces, so the memory needs no read-during-write
    // behaviour (#170).
    // The data stack takes it from 32 words up: below, its bypass and registers
    // cost more than the memory they save. Quartus 23.1 synthesis, sapho_all with
    // the data stack at 8 / 16 / 32 / 64 / 128 words, before -> with SYNC:
    // Cyclone V ALMs 2466 -> 2402, 2585 -> 2408, 2818 -> 2409, 3323 -> 2402,
    // 4569 -> 2411; Cyclone IV logic elements 5822 -> 5889, 6265 -> 5511,
    // 7148 -> 5508, 8878 -> 5509, 12377 -> 5516. Two C++ tests with 16 and 20
    // words grew by 9 and 17 ALMs. A fit of test21 (C++, 128 words, seed 1): Cyclone
    // V 2942 -> 893 ALMs, 71.99 -> 73.01 MHz; Cyclone IV 6857 -> 2019 logic
    // elements, 52.92 -> 52.60 MHz; the worst path, through MLT, is not the
    // stack's. The instruction stack keeps the asynchronous read (its top is a
    // RET's jump address; SYNC was not tried there).
    generate
        if (SYNC) begin : g_top_reg
            wire  [NADDR-1:0] pmenodois = pmenoum - um;
            wire  [NADDR-1:0] raddr = (push) ? pointer : (pop) ? pmenodois : pmenoum;
            logic [NBITS-1:0] rtop;
            always_ff @(posedge clk) if (ce) rtop <= mem[raddr];
            logic byp;
            always_ff @(posedge clk) if (ce) byp <= push;
            logic [NBITS-1:0] bword;
            always_ff @(posedge clk) if (ce) bword <= in;
            assign out = (byp) ? bword : rtop;
        end else begin : g_top_async
            assign out = mem[pmenoum];
        end
    endgenerate

    // Flags
`ifdef YANC_SIM_VIS  // --------------------------------------------------------

    // The words the stack holds, counted apart from the pointer: a full stack of
    // a power-of-two DEPTH has its pointer wrapped to 0, which the hardware reads
    // right (the top is mem[pointer - 1]) but a monitor cannot tell from empty.
    // One bit wider than the pointer, so DEPTH fits.
    localparam logic [NADDR:0] FULL = DEPTH[NADDR:0];
    logic [NADDR:0] fl_cnt = '0;
    wire [NADDR:0] fl_nxt = rst ? '0 : push ? fl_cnt + 1'b1 : pop ? fl_cnt - 1'b1 : fl_cnt;

    logic fl_overflow = 1'b0;  // a push with DEPTH words held, or a pop with none
    // DEPTH words held now: the stack is full, which a program at its deepest
    // point is, with no harm
    logic fl_top;
    logic [NADDR:0] fl_max = '0;  // the most words held
    // the words held, for the waveform: a sign bit on top, as gen_gtkw shows it
    // as a signed number
    logic [NADDR+1:0] pointeri;

    // pointeri is a pure combinational copy -- no self-reference, so it is fine
    // under Verilator.
    always_comb pointeri = {1'b0, fl_cnt};
    always_comb fl_top = (fl_cnt == FULL);

    // fl_overflow ("stack ever overflowed", sticky) and fl_max are STATE: an always
    // @(*) that reads its own output is a latch / comb loop that Verilator flags
    // as UNOPTFLAT and may mis-evaluate. They are registered on the clock, and
    // fl_max on the count's NEXT value, so it changes in the same cycle as the
    // pointer, in Icarus and Verilator alike. They never reset (stats of the run).
    // fl_overflow rises on a real overflow (issue #145). Before, named fl_full,
    // it rose when the stack became full, so asmcomp gave every stack a word
    // more than the program needs to keep a correct program below it.
    always_ff @(posedge clk)
        if (ce) begin
            fl_cnt <= fl_nxt;
            if (!rst && ((push && fl_cnt == FULL) || (!push && pop && fl_cnt == '0)))
                fl_overflow <= 1'b1;
            if (fl_nxt > fl_max) fl_max <= fl_nxt;
        end

`endif  // ---------------------------------------------------------------------

endmodule

// Instruction fetch ----------------------------------------------------------

module instr_fetch #(
    parameter int NBINST     = 8,
    parameter int MINSTW     = 8,
    parameter int ITRADD     = 0,
    parameter int TOAQUIADDR = 0,
    parameter int NBOPCO     = 7,
    parameter int NBOPER     = 9,
    parameter int SDEPTH     = 8,

    parameter int CAL = 0,
    parameter int JIZ = 0,
    parameter int JNZ = 0,
    parameter int TOM = 0,
    parameter int CAD = 0,
    parameter int BOT = 0,
    parameter int BIN = 0,
    parameter int TMB = 0,
    parameter int CDB = 0
) (
    input  logic clk,
    input  logic ce,
    input  logic rst,
    input  logic itr,
    output logic cheguei,
    input  logic tom_go,
    input  logic cad_go,
    input  logic burst_go,

    input  logic [NBINST-1:0] instr,
    output logic [MINSTW-1:0] addr,

    input logic acc_nz,
    output logic [NBOPCO-1:0] opcode,
`ifdef YANC_SIM_VIS
    output logic [NBOPER-1:0] operand,
    output logic [MINSTW-1:0] pc_sim_val
`else
    output logic [NBOPER-1:0] operand
`endif
);

    // Program Counter

    logic [MINSTW-1:0] pc_addr;

    // the PC follows the address fetched (addr, below): one choice of the next
    // address, not two (#169)
    pc #(
        .NBITS(MINSTW)
    ) pc (
        .clk (clk),
        .ce  (ce),
        .rst (rst),
        .data(addr),
`ifdef YANC_SIM_VIS
        .addr(pc_addr),
        .sim (pc_sim_val)
`else
        .addr(pc_addr)
`endif
    );

    // Instruction prefetch

    wire  [NBINST-1:0] pf_instr = instr;
    logic              pf_isp_push;
    logic              pf_isp_pop;
    logic [MINSTW-1:0] pf_addr;
    logic              pf_self;
    logic [MINSTW-1:0] self_addr;

    // the address of the instruction now decoded, for a waiting TOM/CAD or burst:
    // the instruction memory reads synchronously, so it is the address presented
    // in the previous cycle (only with TOM, CAD or a burst in the program)
    generate
        if (TOM != 0 || CAD != 0 || BOT != 0 || BIN != 0 || TMB != 0 || CDB != 0) begin : g_self_blk
            logic [MINSTW-1:0] r_self = '0;
            always_ff @(posedge clk) if (ce) r_self <= addr;
            assign self_addr = r_self;
        end else begin : g_self_blk
            assign self_addr = '0;
        end
    endgenerate

    prefetch #(
        .MINSTW(MINSTW),
        .NBOPCO(NBOPCO),
        .NBOPER(NBOPER),
        .ITRADD(ITRADD),
        .CAL(CAL),
        .JIZ(JIZ),
        .JNZ(JNZ),
        .TOM(TOM),
        .CAD(CAD),
        .BOT(BOT),
        .BIN(BIN),
        .TMB(TMB),
        .CDB(CDB)
    ) pf (
        .rst(rst),
        .tom_go(tom_go),
        .cad_go(cad_go),
        .burst_go(burst_go),
        .self_addr(self_addr),
        .pc_self(pf_self),
        .pc_instr(pc_addr),
        .opcode(opcode),
        .operand(operand),
        .mem_instr(pf_instr),
        .instr_addr(pf_addr),
        .acc_nz(acc_nz),
        .isp_push(pf_isp_push),
        .isp_pop(pf_isp_pop),
        .itr(itr)
    );

    // Instruction stack

    // A #PRACA pulse empties the stack, as a reset does (#188): the pulse restarts
    // the program at ITRADD, where asmcomp checks that both stacks are empty, so
    // every word held when it came (the return addresses of the routines it left,
    // and the push of a CAL in decode) is dropped. Without that, each pulse in a
    // routine left its words behind and the pointer climbed past DEPTH. Only with
    // #ITRAD; the data stack does the same (core, below).
    logic stk_clr;
    generate
        if (ITRADD > 0) begin : g_isp_clr
            assign stk_clr = rst | itr;
        end else begin : g_isp_clr
            assign stk_clr = rst;
        end
    endgenerate

    logic [MINSTW-1:0] stack_out;

    generate
        if (CAL != 0) begin : g_isp_blk
            stack #(
                .NADDR((SDEPTH > 1) ? $clog2(SDEPTH) : 1),
                .DEPTH(SDEPTH),
                .NBITS(MINSTW)
            ) isp (
                .clk (clk),
                .ce  (ce),
                .rst (stk_clr),
                .push(pf_isp_push),
                .pop (pf_isp_pop),
                .in  (pc_addr),
                .out (stack_out)
            );
        end
    endgenerate

    // External interface

    // A RET takes the return address only when neither a reset nor an interrupt
    // does: prefetch has already put them first in pf_addr (0 and ITRADD), and a
    // RET here used to override both (#164, #166), so a reset or an interrupt
    // pulse with a RET in decode went to the return address. The interrupt term
    // exists only with #ITRAD.
    logic ret_go;
    generate
        if (ITRADD > 0) begin : g_ret_go_sel
            assign ret_go = pf_isp_pop & ~rst & ~itr;
        end else begin : g_ret_go_sel
            assign ret_go = pf_isp_pop & ~rst;
        end
    endgenerate

    generate
        if (CAL != 0) begin : g_ret_addr
            assign addr = (ret_go) ? stack_out : pf_addr;
        end else begin : g_ret_addr
            assign addr = pf_addr;
        end
    endgenerate

    // #TOAQUI marker: cheguei is 1 while the address fetched is TOAQUIADDR, i.e.
    // the instruction at the marker is about to be executed. It compares addr,
    // the address the instruction memory gets, after the return address of a
    // RET: prefetch's own choice, which it compared before, is not the return
    // address on a RET, so a marker reached through a return never raised it
    // (#189). Nor is the PC register: it holds the address fetched in the
    // previous cycle plus 1 (module pc), the next one in sequence.
    generate
        if (TOAQUIADDR > 0) begin : g_toaqui_pin
            assign cheguei = (addr == TOAQUIADDR[MINSTW-1:0]);
        end else begin : g_toaqui_pin
            assign cheguei = 1'b0;
        end
    endgenerate

endmodule

// Control of ALU input in1 ---------------------------------------------------

module ula_in1_ctrl #(
    parameter int NUBITS = 8
) (
    input logic clk,
    input logic ce,
    input logic rst,
    input logic pop,
    input logic [NUBITS-1:0] mem,
    input logic [NUBITS-1:0] stack,
    output logic [NUBITS-1:0] out
);

    // stkr has no reset: popr, which picks it, is reset, so its value in and
    // right after a reset is never read; a reset it does not need can keep a
    // tool from packing it (#172)
    logic popr;
    always_ff @(posedge clk)
        if (ce)
            if (rst) popr <= 1'b0;
            else popr <= pop;
    logic [NUBITS-1:0] stkr;
    always_ff @(posedge clk) if (ce) stkr <= stack;

    assign out = (popr) ? stkr : mem;

endmodule

// Control of ALU input in2 ---------------------------------------------------

module ula_in2_ctrl #(
    parameter int NUBITS = 8
) (
    input logic clk,
    input logic ce,
    input logic rst,
    input logic req_in,
    input logic [NUBITS-1:0] acc,
    input logic [NUBITS-1:0] io_in,
    output logic [NUBITS-1:0] out
);

    // ior has no reset, as stkr: req_inr, which picks it, is reset (#172)
    logic req_inr;
    always_ff @(posedge clk)
        if (ce)
            if (rst) req_inr <= 1'b0;
            else req_inr <= req_in;
    logic [NUBITS-1:0] ior;
    always_ff @(posedge clk) if (ce) ior <= io_in;

    assign out = (req_inr) ? ior : acc;

endmodule

// Indirect addressing --------------------------------------------------------

module rel_addr #(
    parameter int MDATAW = 8,
    parameter int FFTSIZ = 3,
    parameter int USEFFT = 1
) (
    input logic use_oft,
    input logic fft,
    input logic [MDATAW-1:0] offset,
    input logic [MDATAW-1:0] addr,
    output logic [MDATAW-1:0] out
);

    generate
        if (USEFFT != 0) begin : g_fft_offset
            logic [FFTSIZ-1:0] aux;

            always_comb for (int i = 0; i < FFTSIZ; i++) aux[i] = offset[FFTSIZ-1-i];

            // the index's low FFTSIZ bits reversed (the FFT's order); the bits above
            // them, when the data memory has any, kept. A memory of exactly
            // 2^FFTSIZ words (an FFT array and nothing else) has none above:
            // offset[MDATAW-1:FFTSIZ] was then a reversed part-select that Icarus
            // refuses (#168). asmcomp refuses a smaller memory.
            logic [MDATAW-1:0] add;
            if (FFTSIZ < MDATAW) begin : g_keep_hi
                assign add = (fft) ? {offset[MDATAW-1:FFTSIZ], aux} : offset;
            end else begin : g_all_rev
                assign add = (fft) ? aux[MDATAW-1:0] : offset;
            end

            assign out = (use_oft) ? add + addr : addr;
        end else begin : g_fft_offset
            assign out = (use_oft) ? offset + addr : addr;
        end
    endgenerate

endmodule

// Memory-addressing control --------------------------------------------------

module mem_ctrl #(
    parameter int NUBITS = 8,
    parameter int MDATAW = 8,
    parameter int FFTSIZ = 3,

    parameter int ISI = 0,
    parameter int ILI = 0
) (
    input logic              sti,
    input logic              ldi,
    input logic              fft,
    input logic              wr,
    input logic [NUBITS-1:0] ula,        // the word a write stores
    input logic [NUBITS-1:0] idx,        // the read index: the ALU before the float normaliser
    input logic [MDATAW-1:0] base_addr,
    input logic [MDATAW-1:0] stk_ofst,

    output logic mem_wr,
    output logic [MDATAW-1:0] mem_addr_rd,
    output logic [MDATAW-1:0] mem_addr_wr,
    output logic [NUBITS-1:0] mem_data_wr
);

    assign mem_data_wr = ula;
    assign mem_wr      = wr;

    // the address is always base + index: the operand field plus the acc (read)
    // or plus the data-stack top (write). A pointer is dereferenced with a raw
    // base of 0 in the operand field (LDI 0 / STI 0), or of the constant offset
    // it is read at (LDI 3 = mem[acc + 3]). The FFT bit reversal of the index
    // (x[k) in C+-) is built into the read path when the program uses ILI and
    // into the write path when it uses ISI (cmm_fft_rd / cmm_fft_wr). The read
    // index leaves the normaliser out (asmcomp puts a NOP between a normalised
    // operation and an LDI/ILI right after it, as for JIZ).
    rel_addr #(
        .MDATAW(MDATAW),
        .FFTSIZ(FFTSIZ),
        .USEFFT(ILI)
    ) ra_rd (
        .use_oft(ldi),
        .fft(fft),
        .offset(idx[MDATAW-1:0]),
        .addr(base_addr),
        .out(mem_addr_rd)
    );
    rel_addr #(
        .MDATAW(MDATAW),
        .FFTSIZ(FFTSIZ),
        .USEFFT(ISI)
    ) ra_wr (
        .use_oft(sti),
        .fft(fft),
        .offset(stk_ofst),
        .addr(base_addr),
        .out(mem_addr_wr)
    );

endmodule

// I/O controller -------------------------------------------------------------

// The port number is the instruction's operand, all NBOPER bits of it. It used
// to come cut to the data-address width (MDATAW): a program with few
// variables and more ports lost the port number's top bits (out_en went x in
// simulation, out(2) could reach port 0 on a board). asmcomp sizes NBOPER to
// hold the highest port; the operand is zero-extended here as well, so no
// select falls outside it.

module io_ctrl #(
    parameter int NBOPER = 8,
    parameter int NBIOIN = 8,
    parameter int NBIOOU = 8,
    parameter int INN = 0,
    parameter int F_INN = 0,
    parameter int P_INN = 0,
    parameter int PF_INN = 0,
    parameter int OUT = 0
) (
    input logic clk,
    input logic ce,
    input logic rst,
    input logic req_in,
    input logic out_en,
    input logic [NBOPER-1:0] opnd,

    output logic en_in,
    output logic [NBIOIN-1:0] addr_in,

    output logic en_out,
    output logic [NBIOOU-1:0] addr_out
);

    localparam int AW = (NBOPER > NBIOIN) ? ((NBOPER > NBIOOU) ? NBOPER : NBIOOU)
                                  : ((NBIOIN > NBIOOU) ? NBIOIN : NBIOOU);
    wire [AW-1:0] addr = opnd;  // zero-extended when narrower

    generate
        if ((INN | F_INN | P_INN | PF_INN) != 0) begin : g_en_in_sel
            assign en_in = req_in;
        end else begin : g_en_in_sel
            assign en_in = 1'b0;
        end
    endgenerate
    generate
        if ((INN | F_INN | P_INN | PF_INN) != 0) begin : g_addr_in_sel
            assign addr_in = addr[NBIOIN-1:0];
        end else begin : g_addr_in_sel
            assign addr_in = '0;
        end
    endgenerate

    // the output side only with OUT (#172): a program that only reads had both
    // registers, addr_out loading the operand of every instruction. The port
    // number now loads in OUT's cycle alone and holds until the next OUT.
    generate
        if (OUT != 0) begin : g_out_side
            logic              en_r = 1'b0;
            logic [NBIOOU-1:0] addr_r = '0;
            always_ff @(posedge clk)
                if (ce)
                    if (rst) en_r <= 1'b0;
                    else en_r <= out_en;
            always_ff @(posedge clk)
                if (ce)
                    if (rst) addr_r <= 0;
                    else if (out_en) addr_r <= addr[NBIOOU-1:0];
            assign en_out   = en_r;
            assign addr_out = addr_r;
        end else begin : g_out_side
            assign en_out   = 1'b0;
            assign addr_out = '0;
        end
    endgenerate

endmodule

// ****************************************************************************
// Main circuit ***************************************************************
// ****************************************************************************

module core #(
    // -------------------------------------------------------------------------
    // Internal configuration parameters ---------------------------------------
    // -------------------------------------------------------------------------

    // data flow
    // Number of opcode bits (do not change without updating the instr_decoder)
    parameter int NBOPCO = 7,
    parameter int NBOPER = 9,  // Operand width (bits)
    parameter int ITRADD = 0,  // Interrupt address (PC jumps here while itr=1)
    // #TOAQUI marker address (cheguei is 1 while the address fetched is TOAQUIADDR)
    parameter int TOAQUIADDR = 0,

    // memories
    // 6: $clog2 of processor.sv's 64 words, the one default set (#185)
    parameter int MDATAW = 6,               // Number of address bits for data memory
    parameter int MINSTW = 6,               // Number of address bits for instruction memory
    parameter int NBINST = NBOPCO + NBOPER, // Instruction-memory width (bits)

    // -------------------------------------------------------------------------
    // User-configured parameters ----------------------------------------------
    // -------------------------------------------------------------------------

    // data flow
    parameter int NUBITS = 32,  // Data width (bits)
    parameter int NBMANT = 23,  // Mantissa width (bits)
    parameter int NBEXPO = 8,   // Exponent width (bits)
    // defaults: the one set named at the top of processor.sv

    // memories
    parameter int SDEPTH = 128,  // Instruction stack depth
    parameter int DDEPTH = 128,  // Data stack depth

    // inputs and Outputs
    parameter int NBIOIN = 2,  // Number of IO address bits - input
    parameter int NBIOOU = 2,  // Number of IO address bits - output

    // arithmetic constants
    // norm() divisor (NRM/NRM_M): a power of two, asmcomp enforces it
    parameter logic signed [NUBITS-1:0] NUGAIN = 128,
    parameter int FFTSIZ = 3,  // ILI size for bit reversal
    // Float rounding level (#FROUND): 0 legacy, 1 truncation + saturation, 2 round to nearest even
    parameter int FROUND = 0,
    // Pipeline options (#PIPELN, #237, #240), added up: 1 short jump test and read index, 2
    // two-cycle MLT, 4 two-cycle normaliser; 0 today's core
    parameter int PIPELN = 0,

    // links to partner processors (docs/design/toma-and-cade-links.md): link k is
    // built only where its bit is set; the opcode parameters TOM/CAD say
    // whether the instructions exist at all
    parameter int NLINK = 1,  // number of link slots (highest link number used + 1)
    parameter logic [NLINK-1:0] TOMS = 0,  // bit k: the program has TOM k
    parameter logic [NLINK-1:0] CADS = 0,  // bit k: the program has CAD k
    // bit k: link k's partner runs on my clock (_sync forms): no synchronizer
    parameter logic [NLINK-1:0] LSYNC = 0,

    // -------------------------------------------------------------------------
    // Dynamically configured parameters ---------------------------------------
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

    // in place: k = k + 1 in memory, the acc gets it (#203)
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
    parameter int F_ROT = 0,  // nearest power-of-two square-root approximation (with ACC)
    parameter int F_SU1 = 0,  // floating-point subtraction at input 1
    parameter int F_SU2 = 0,  // floating-point subtraction at input 2
    parameter int SF_SU1 = 0,  // floating-point subtraction at input 1 with stack
    parameter int SF_SU2 = 0,  // floating-point subtraction at input 2 with stack
    parameter int F_SCL = 0,  // scale float by 2^k, k from memory
    parameter int SF_SCL = 0,  // scale float by 2^k, k from stack
    parameter int XPO = 0,  // base-2 exponent of float (acc) as int
    parameter int XPO_M = 0  // base-2 exponent of float (memory) as int
) (
    input logic clk,
    input logic ce,
    input logic rst,

    input  logic [NBINST-1:0] instr,
    output logic [MINSTW-1:0] instr_addr,

    output logic mem_wr,
    output logic [MDATAW-1:0] mem_addr_rd,
    output logic [MDATAW-1:0] mem_addr_wr,
    input logic [NUBITS-1:0] mem_data_rd,
    output logic [NUBITS-1:0] mem_data_wr,

    input logic [NUBITS-1:0] io_in,
    output logic [NBIOIN-1:0] addr_in,
    output logic [NBIOOU-1:0] addr_out,
    output logic req_in,
    output logic out_en,
    // the output ports' data: the ALU output, or a burst's word (#242)
    output logic [NUBITS-1:0] io_out,

    input  logic itr,
    output logic cheguei,

    // the links to partner processors, one bit / word per link
    output logic [NLINK       -1:0] toma,  // my T per link: flipped when I offer a value
    output logic [NLINK       -1:0] cade,  // my C per link: flipped when I take one
    input logic [NLINK       -1:0] valeu,  // the partner's C (TOM: has my value been taken?)
    input logic [NLINK       -1:0] taqui,  // the partner's T (CAD: is a value offered?)
    // the partners' toma_dado, link k at bits k*NUBITS (CAD k reads it)
    input logic [NLINK*NUBITS-1:0] cade_dado,
    output logic [NUBITS      -1:0] toma_dado,  // my offered value, the same for every link
    // the link bursts (#262): on a _sync link the words after the first come
    // one a clock with toma_vld; toma_fim marks the last one, on every link
    output logic toma_vld,  // a burst word on toma_dado this cycle (_sync links)
    output logic toma_fim,  // the word offered, or on toma_dado with toma_vld, is the block's last
    input logic [NLINK       -1:0] cade_vld,  // the partners' toma_vld, one per link
    // the partners' toma_fim, one per link
`ifdef YANC_SIM_VIS
    input logic [NLINK       -1:0] cade_fim,
    output logic [MINSTW-1:0] pc_sim_val
`else
    input logic [NLINK       -1:0] cade_fim
`endif
);

    // Instruction fetch ----------------------------------------------------------

    logic              acc_nz;
    logic [NBOPCO-1:0] if_opcode;
    logic [NBOPER-1:0] if_operand;
    logic tom_go, cad_go;
    logic burst_go;  // the burst ends this cycle (#242, #260)
    // the burst sends a word; it reads one; it pops its size (#242, #260)
    logic b_send, b_req, b_pop;
    logic              b_ctk;  // CDB takes the partner's word this cycle (#262)
    logic [NUBITS-1:0] b_word;  // the word TMB offers, toma_dado with TMB (#262)

    instr_fetch #(
        .NBINST(NBINST),
        .MINSTW(MINSTW),
        .ITRADD(ITRADD),
        .TOAQUIADDR(TOAQUIADDR),
        .NBOPCO(NBOPCO),
        .NBOPER(NBOPER),
        .SDEPTH(SDEPTH),
        .CAL(CAL),
        .JIZ(JIZ),
        .JNZ(JNZ),
        .TOM(TOM),
        .CAD(CAD),
        .BOT(BOT),
        .BIN(BIN),
        .TMB(TMB),
        .CDB(CDB)
    ) instr_fetch (
        .clk(clk),
        .ce(ce),
        .rst(rst),
        .itr(itr),
        .cheguei(cheguei),
        .tom_go(tom_go),
        .cad_go(cad_go),
        .burst_go(burst_go),
        .instr(instr),
        .addr(instr_addr),
        .acc_nz(acc_nz),
        .opcode(if_opcode),
`ifdef YANC_SIM_VIS
        .operand(if_operand),
        .pc_sim_val(pc_sim_val)
`else
        .operand(if_operand)
`endif
    );

    // toma / cade: the links to partner processors ------------------------------
    // (docs/design/toma-and-cade.md, docs/design/toma-and-cade-links.md) On each link each side
    // owns one bit: the writer flips T when it offers a value, the reader flips C
    // when it takes it; a value waits while T != C. TOM k and CAD k (the operand is
    // the link number) jump to themselves (prefetch) until *_go. Every opcode the
    // prefetch shows is executed, so a looping TOM/CAD is seen here once per
    // cycle. The bits are levels in flip-flops: two looping processors see each
    // other's instruction one cycle per turn and could miss one-cycle pulses.
    // Unless the program used a _sync form on link k (LSYNC[k]), the partner's
    // bit enters through two flip-flops on my clock, and the writer holds its
    // value still while T is seen: toma_dado is a register loaded when T flips,
    // the accumulator itself without #ITRAD (#171, g_toma_reg below).
    // Built only where needed: link k only with its TOMS/CADS bit; the operand is
    // compared and the links multiplexed only with TOM (or CAD) on two or more.

    localparam logic [NBOPCO-1:0] OpTom = 21, OpCad = 22;
    // the bursts out (#242) and in (#260)
    localparam logic [NBOPCO-1:0] OpBot = 116, OpBin = 117;
    localparam logic [NBOPCO-1:0] OpTmb = 118, OpCdb = 119;  // the link bursts (#262)
    localparam bit TOMX = ((TOM | TMB) != 0);  // the writer's side of a link: TOM or TMB
    localparam bit CADX = ((CAD | CDB) != 0);  // the reader's side: CAD or CDB

    function automatic int n_ones(input logic [NLINK-1:0] m);
        n_ones = 0;
        for (int i = 0; i < NLINK; i++) n_ones = n_ones + m[i];
    endfunction

    localparam int NTom = n_ones(TOMS);
    localparam int NCad = n_ones(CADS);

    logic [NLINK-1:0] tgo, cgo;  // per link: TOM k / CAD k may go on

    // the link number: TOM k and CAD k carry it in their operand, and asmcomp
    // makes NLINK the highest number used + 1, so its low LW bits are the whole
    // number. The selects compare and index those bits, not the whole operand
    // (#172).
    localparam int LW = (NLINK > 1) ? $clog2(NLINK) : 1;
    wire  [   LW-1:0] lnum = if_operand[LW-1:0];
    logic [NLINK-1:0] toffer;  // per link: this cycle T flips
    wire              tom_offer = |toffer;
    // the link bursts (#262): the burst controller (below) flips T or C of the
    // link in its operand, and reads whether the partner took the word offered
    // (c_eq) and whether one is offered (t_ne)
    logic b_tflip, b_cflip;  // the controller flips T (TMB) / C (CDB) this cycle
    logic [NLINK-1:0]
        c_eq, t_ne;  // per link: the partner's C equals my T / its T differs from my C

    genvar k;
    generate
        for (k = 0; k < NLINK; k++) begin : g_lnk

            // TOM k --------------------------------------------------------------
            if (TOMX && TOMS[k]) begin : g_t
                logic rT = 1'b0;  // T
                logic rW = 1'b0;  // offered, waiting to be taken: T flips once per TOM
                logic c_in;  // the partner's C, on my clock
                logic me;  // the TOM in decode is TOM k
                if (LSYNC[k]) begin : g_sync
                    assign c_in = valeu[k];
                end else begin : g_sync
                    logic s1 = 1'b0, s2 = 1'b0;
                    always_ff @(posedge clk)
                        if (ce) begin
                            s1 <= valeu[k];
                            s2 <= s1;
                        end
                    assign c_in = s2;
                end
                if (NTom > 1) begin : g_sel
                    assign me = (if_opcode == OpTom) & (lnum == k);
                end else begin : g_sel
                    assign me = (if_opcode == OpTom);
                end
                wire bf = b_tflip & ((NTom > 1) ? (lnum == k) : 1'b1);  // TMB k offers a word
                assign toffer[k] = me & ~rW;
                always_ff @(posedge clk)
                    if (ce) begin
                        if (rst) begin
                            rT <= 1'b0;
                            rW <= 1'b0;
                        end else if (bf) begin
                            rT <= ~rT;
                        end else if (me) begin
                            if (!rW) begin
                                rT <= ~rT;
                                rW <= 1'b1;
                            end else if (c_in == rT) rW <= 1'b0;
                        end
                    end
                assign toma[k] = rT;
                assign tgo[k]  = rW & (c_in == rT);
                assign c_eq[k] = (c_in == rT);
`ifdef YANC_SIM_VIS  // --------------------------------------------------------
                // A #PRACA pulse while this TOM waits leaves rW (and rD) as they are:
                // the first TOM k after the restart finds rW set, offers nothing new
                // and goes on once the partner takes the word offered before the
                // pulse, so the new word is lost (#188). The hardware cannot undo it
                // (the partner may already have seen T flip), so the simulation says
                // so; an exception code of its own is left to #36.
                if (ITRADD > 0) begin : g_itr_warn
                    logic itr_q = 1'b0;
                    // not an always_ff: Icarus warns of a $display in one, on every run
                    always @(posedge clk)
                        if (ce) begin
                            itr_q <= itr;
                            if (!rst && itr && !itr_q && rW)
                                $display(
                                    {
                                        "Warning: a #PRACA pulse at %0t while toma(%0d) waits: ",
                                        "the first toma(%0d) after the restart hands over ",
                                        "the word offered before the pulse (#188)"
                                    },
                                    $time,
                                    k,
                                    k
                                );
                        end
                end
`endif  // ---------------------------------------------------------------------
            end else begin : g_t
                assign toffer[k] = 1'b0;
                assign toma  [k] = 1'b0;
                assign tgo   [k] = 1'b0;
                assign c_eq  [k] = 1'b0;
            end

            // CAD k --------------------------------------------------------------
            if (CADX && CADS[k]) begin : g_c
                logic rC = 1'b0;  // C
                logic t_in;  // the partner's T, on my clock
                logic me;  // the CAD in decode is CAD k
                if (LSYNC[k]) begin : g_sync
                    assign t_in = taqui[k];
                end else begin : g_sync
                    logic s1 = 1'b0, s2 = 1'b0;
                    always_ff @(posedge clk)
                        if (ce) begin
                            s1 <= taqui[k];
                            s2 <= s1;
                        end
                    assign t_in = s2;
                end
                if (NCad > 1) begin : g_sel
                    assign me = (if_opcode == OpCad) & (lnum == k);
                end else begin : g_sel
                    assign me = (if_opcode == OpCad);
                end
                // CDB k takes the word offered
                wire bf = b_cflip & ((NCad > 1) ? (lnum == k) : 1'b1);
                always_ff @(posedge clk)
                    if (ce) begin
                        if (rst) rC <= 1'b0;
                        else if ((me | bf) && t_in != rC) rC <= ~rC;
                    end
                assign cade[k] = rC;
                assign cgo[k]  = (t_in != rC);
                assign t_ne[k] = (t_in != rC);
            end else begin : g_c
                assign cade[k] = 1'b0;
                assign cgo[k]  = 1'b0;
                assign t_ne[k] = 1'b0;
            end

        end
    endgenerate

    // the go of the TOM / CAD in decode: with one link of the kind its bit alone
    // (the others are 0), with more the operand picks it
    generate
        if (NTom > 1) begin : g_tom_go_sel
            assign tom_go = tgo[lnum];
        end else begin : g_tom_go_sel
            assign tom_go = |tgo;
        end
        if (NCad > 1) begin : g_cad_go_sel
            assign cad_go = cgo[lnum];
        end else begin : g_cad_go_sel
            assign cad_go = |cgo;
        end
    endgenerate

    // the word CAD reads: with one CAD link that link's word, with more the
    // operand picks it (the multiplexer a fan-in costs)
    function automatic int first_one(input logic [NLINK-1:0] m);
        first_one = 0;
        for (int i = NLINK - 1; i >= 0; i--) if (m[i]) first_one = i;
    endfunction
    localparam int CadOne = first_one(CADS);

    logic [NUBITS-1:0] cad_word;
    generate
        if (NCad > 1) begin : g_cad_word_sel
            assign cad_word = cade_dado[lnum*NUBITS+:NUBITS];
        end else begin : g_cad_word_sel
            assign cad_word = cade_dado[CadOne*NUBITS+:NUBITS];
        end
    endgenerate

    // the link of the burst in decode (#262), picked as the word above: whether
    // the partner took the word offered, whether one is offered, the partner's
    // valid and last-word bits, and whether the link is _sync
    localparam int TomOne = first_one(TOMS);
    logic b_ack, b_tne, b_vld, b_fim, b_lsw, b_lsr;
    generate
        if (NTom > 1) begin : g_b_wsel
            assign b_ack = c_eq[lnum];
            assign b_lsw = LSYNC[lnum];
        end else begin : g_b_wsel
            assign b_ack = c_eq[TomOne];
            assign b_lsw = LSYNC[TomOne];
        end
        if (NCad > 1) begin : g_b_rsel
            assign b_tne = t_ne[lnum];
            assign b_vld = cade_vld[lnum];
            assign b_fim = cade_fim[lnum];
            assign b_lsr = LSYNC[lnum];
        end else begin : g_b_rsel
            assign b_tne = t_ne[CadOne];
            assign b_vld = cade_vld[CadOne];
            assign b_fim = cade_fim[CadOne];
            assign b_lsr = LSYNC[CadOne];
        end
    endgenerate

    // Instruction decoder --------------------------------------------------------

    wire  [NBOPCO-1:0] id_opcode = if_opcode;

    logic [       5:0] id_ula_op;
    logic id_dsp_push, id_dsp_pop;
    logic id_sti, id_ldi, id_fft, id_wr, id_inc;
    logic id_req_in, id_out_en;

    instr_dec #(
        .NBOPCO(NBOPCO),
        .LOD(LOD),
        .P_LOD(P_LOD),
        .LDI(LDI),
        .ILI(ILI),
        .SET(SET),
        .SET_P(SET_P),
        .STI(STI),
        .ISI(ISI),
        .PSH(PSH),
        .POP(POP),
        .INN(INN),
        .F_INN(F_INN),
        .P_INN(P_INN),
        .PF_INN(PF_INN),
        .OUT(OUT),
        .ADD(ADD),
        .S_ADD(S_ADD),
        .F_ADD(F_ADD),
        .SF_ADD(SF_ADD),
        .MLT(MLT),
        .S_MLT(S_MLT),
        .F_MLT(F_MLT),
        .SF_MLT(SF_MLT),
        .DIV(DIV),
        .S_DIV(S_DIV),
        .F_DIV(F_DIV),
        .SF_DIV(SF_DIV),
        .MOD(MOD),
        .S_MOD(S_MOD),
        .SGN(SGN),
        .S_SGN(S_SGN),
        .F_SGN(F_SGN),
        .SF_SGN(SF_SGN),
        .NEG(NEG),
        .NEG_M(NEG_M),
        .P_NEG_M(P_NEG_M),
        .F_NEG(F_NEG),
        .F_NEG_M(F_NEG_M),
        .PF_NEG_M(PF_NEG_M),
        .ABS(ABS),
        .ABS_M(ABS_M),
        .P_ABS_M(P_ABS_M),
        .F_ABS(F_ABS),
        .F_ABS_M(F_ABS_M),
        .PF_ABS_M(PF_ABS_M),
        .PST(PST),
        .PST_M(PST_M),
        .P_PST_M(P_PST_M),
        .F_PST(F_PST),
        .F_PST_M(F_PST_M),
        .PF_PST_M(PF_PST_M),
        .NRM(NRM),
        .NRM_M(NRM_M),
        .P_NRM_M(P_NRM_M),
        .I2F(I2F),
        .I2F_M(I2F_M),
        .P_I2F_M(P_I2F_M),
        .F2I(F2I),
        .F2I_M(F2I_M),
        .P_F2I_M(P_F2I_M),
        .AND(AND),
        .S_AND(S_AND),
        .ORR(ORR),
        .S_ORR(S_ORR),
        .XOR(XOR),
        .S_XOR(S_XOR),
        .INV(INV),
        .INV_M(INV_M),
        .P_INV_M(P_INV_M),
        .LAN(LAN),
        .S_LAN(S_LAN),
        .LOR(LOR),
        .S_LOR(S_LOR),
        .LIN(LIN),
        .LIN_M(LIN_M),
        .P_LIN_M(P_LIN_M),
        .LES(LES),
        .S_LES(S_LES),
        .F_LES(F_LES),
        .SF_LES(SF_LES),
        .GRE(GRE),
        .S_GRE(S_GRE),
        .F_GRE(F_GRE),
        .SF_GRE(SF_GRE),
        .EQU(EQU),
        .S_EQU(S_EQU),
        .SHL(SHL),
        .S_SHL(S_SHL),
        .SHR(SHR),
        .S_SHR(S_SHR),
        .SRS(SRS),
        .S_SRS(S_SRS),
        .INC(INC),
        .P_INC(P_INC),
        .QUO(QUO),
        .REM(REM),
        .F_QUO(F_QUO),
        .MLH(MLH),
        .S_MLH(S_MLH),
        .BOT(BOT),
        .BIN(BIN),
        .TMB(TMB),
        .CDB(CDB),
        .F_ROT(F_ROT),
        .F_SU1(F_SU1),
        .F_SU2(F_SU2),
        .SF_SU1(SF_SU1),
        .SF_SU2(SF_SU2),
        .F_SCL(F_SCL),
        .SF_SCL(SF_SCL),
        .XPO(XPO),
        .XPO_M(XPO_M)
    ) id (
        .clk(clk),
        .ce(ce),
        .rst(rst),
        .opcode(id_opcode),
        .push(id_dsp_push),
        .pop(id_dsp_pop),
        .ula_op(id_ula_op),
        .mem_wr(id_wr),
        .req_in(id_req_in),
        .out_en(id_out_en),
        .ldi(id_ldi),
        .sti(id_sti),
        .fft(id_fft),
        .inc(id_inc)
    );

    // Data stack -----------------------------------------------------------------

    wire sp_push = id_dsp_push;
    // and the burst's pop of its size (#242), which the ALU's in1 does not see
    wire sp_pop = id_dsp_pop | b_pop;
    logic [NUBITS-1:0] sp_in, sp_data;

    // a #PRACA pulse empties it, as the instruction stack (instr_fetch): the push
    // or pop of the instruction in decode is dropped with the rest (#188)
    logic sp_clr;
    generate
        if (ITRADD > 0) begin : g_sp_clr_sel
            assign sp_clr = rst | itr;
        end else begin : g_sp_clr_sel
            assign sp_clr = rst;
        end
    endgenerate

    stack #(
        .NADDR((DDEPTH > 1) ? $clog2(DDEPTH) : 1),  // a 1-word stack still has a 1-bit pointer
        .DEPTH(DDEPTH),
        .NBITS(NUBITS),
        .SYNC (DDEPTH >= 32)
    ) sp (
        .clk (clk),
        .ce  (ce),
        .rst (sp_clr),
        .push(sp_push),
        .pop (sp_pop),
        .in  (sp_in),
        .out (sp_data)
    );

    // ALU input controls ---------------------------------------------------------

    logic [NUBITS-1:0] ula_data_in1;
    logic [NUBITS-1:0] ula_data_in2;
    logic [NUBITS-1:0] uic_acc;

    // Accumulator register, declared up here (ahead of the g_uic_in2 generate that
    // references it in its else arm) so the reference is backward. iverilog v13
    // rejects use-before-declaration; v12 tolerated it.
    logic signed [NUBITS-1:0] racc = '0;

    // input in1
    ula_in1_ctrl #(
        .NUBITS(NUBITS)
    ) uic1 (
        .clk(clk),
        .ce(ce),
        .rst(rst),
        .pop(id_dsp_pop),
        .mem(mem_data_rd),
        .stack(sp_data),
        .out(ula_data_in1)
    );

    // input in2
    // CAD reads the partner's out bus through the same path as INN, but raises no
    // req_in outside: the choice between io_in and cade_dado is made in here, and
    // only a program with both pays for it.
    // BIN's words come in as INN's do (#260)
    localparam bit HasInn = ((INN | P_INN | F_INN | PF_INN | BIN) != 0);
    localparam bit HasCad = CADX;  // CDB's words come in as CAD's do (#262)
    generate
        if (HasInn && HasCad) begin : g_uic_in2
            wire              is_cad = (id_opcode == OpCad) | b_ctk;
            wire [NUBITS-1:0] in_sel = (is_cad) ? cad_word : io_in;
            ula_in2_ctrl #(
                .NUBITS(NUBITS)
            ) uic2 (
                .clk(clk),
                .ce(ce),
                .rst(rst),
                .req_in(id_req_in | b_req | is_cad),
                .acc(uic_acc),
                .io_in(in_sel),
                .out(ula_data_in2)
            );
        end else if (HasCad) begin : g_uic_in2  // cade() and no in(): the partner is the only input
            ula_in2_ctrl #(
                .NUBITS(NUBITS)
            ) uic2 (
                .clk(clk),
                .ce(ce),
                .rst(rst),
                .req_in((id_opcode == OpCad) | b_ctk),
                .acc(uic_acc),
                .io_in(cad_word),
                .out(ula_data_in2)
            );
        end else if (HasInn) begin : g_uic_in2  // in() only: as before the link existed
            ula_in2_ctrl #(
                .NUBITS(NUBITS)
            ) uic2 (
                .clk(clk),
                .ce(ce),
                .rst(rst),
                .req_in(id_req_in | b_req),
                .acc(uic_acc),
                .io_in(io_in),
                .out(ula_data_in2)
            );
        end else begin : g_uic_in2
            assign ula_data_in2 = racc;
        end
    endgenerate

    // Arithmetic Logic Unit ------------------------------------------------------

    logic signed [NUBITS-1:0] ula_out;
    // ula_out without the normalised operations and the slots' results
    logic [NUBITS-1:0] ula_fast;
    logic fj_ok, fj_nz;  // #PIPELN option 1: a load or a compare in execution, and its zero test
    logic fi_ok;  // #PIPELN option 1: a load or an add in execution, and the read index it gives
    logic [NUBITS-1:0] fi_idx;

    // INC k (#203) runs as an ADD whose second operand is 1: the ALU's adder takes
    // 1 instead of the accumulator the cycle INC executes, which is the cycle
    // after its decode, as id_ula_op (registered in instr_dec). Only with INC
    logic ex_inc;
    generate
        if ((INC | P_INC) != 0) begin : g_inc_ex
            // the same start as inc_w (g_inc_wr, below): without #PRACA the two are
            // equal, and the synthesis keeps one
            logic r = 1'b0;
            always_ff @(posedge clk)
                if (ce)
                    if (rst) r <= 1'b0;
                    else r <= id_inc;
            assign ex_inc = r;
        end else begin : g_inc_ex
            assign ex_inc = 1'b0;
        end
    endgenerate

    ula #(
        .NUBITS (NUBITS),
        .NBMANT (NBMANT),
        .NBEXPO (NBEXPO),
        .NUGAIN (NUGAIN),
        .FROUND (FROUND),
        .PIPELN (PIPELN),
        .ADD    (ADD | S_ADD | INC | P_INC),
        .F_ADD  (F_ADD | SF_ADD),
        .MLT    (MLT | S_MLT),
        .MLH    (MLH | S_MLH),
        .F_MLT  (F_MLT | SF_MLT),
        .DIV    (DIV | S_DIV),
        .F_DIV  (F_DIV | SF_DIV),
        .MOD    (MOD | S_MOD),
        .SGN    (SGN | S_SGN),
        .F_SGN  (F_SGN | SF_SGN),
        .NEG    (NEG),
        .NEG_M  (NEG_M | P_NEG_M),
        .F_NEG  (F_NEG),
        .F_NEG_M(F_NEG_M | PF_NEG_M),
        .ABS    (ABS),
        .ABS_M  (ABS_M | P_ABS_M),
        .F_ABS  (F_ABS),
        .F_ABS_M(F_ABS_M | PF_ABS_M),
        .PST    (PST),
        .PST_M  (PST_M | P_PST_M),
        .F_PST  (F_PST),
        .F_PST_M(F_PST_M | PF_PST_M),
        .NRM    (NRM),
        .NRM_M  (NRM_M | P_NRM_M),
        .I2F    (I2F | F_INN | PF_INN),
        .I2F_M  (I2F_M | P_I2F_M),
        .F2I    (F2I),
        .F2I_M  (F2I_M | P_F2I_M),
        .AND    (AND | S_AND),
        .ORR    (ORR | S_ORR),
        .XOR    (XOR | S_XOR),
        .INV    (INV),
        .INV_M  (INV_M | P_INV_M),
        .LAN    (LAN | S_LAN),
        .LOR    (LOR | S_LOR),
        .LIN    (LIN),
        .LIN_M  (LIN_M | P_LIN_M),
        .LES    (LES | S_LES),
        .F_LES  (F_LES | SF_LES),
        .GRE    (GRE | S_GRE),
        .F_GRE  (F_GRE | SF_GRE),
        .EQU    (EQU | S_EQU),
        .SHL    (SHL | S_SHL),
        .SHR    (SHR | S_SHR),
        .SRS    (SRS | S_SRS),
        .F_ROT  (F_ROT),
        .F_SU1  (F_SU1 | SF_SU1),
        .F_SU2  (F_SU2 | SF_SU2),
        .F_SCL  (F_SCL | SF_SCL),
        .XPO    (XPO),
        .XPO_M  (XPO_M),
        .INC    (INC | P_INC)
    ) ula (
        .op(id_ula_op),
        .in1(ula_data_in1),
        .in2(ula_data_in2),
        .out(ula_out),
        .out_fast(ula_fast),
        .fj_ok(fj_ok),
        .fj_nz(fj_nz),
        .fi_ok(fi_ok),
        .fi_idx(fi_idx),
        .clk(clk),
        .ce(ce),
        .inc(ex_inc)
    );

    assign sp_in = ula_out;

    // Accumulator ----------------------------------------------------------------
    // (the racc reg itself is declared earlier, above the g_uic_in2 generate)

    always_ff @(posedge clk)
        if (ce)
            if (rst) racc <= 0;
            else racc <= ula_out;  // synchronous reset (FPGA-friendly)

    // toma_dado: the value the partners' CAD reads, one for every link (a writer
    // is inside one TOM at a time and leaves it only once the value was taken).
    // A register loaded in the cycle T flips, so the word is still when the
    // partner sees T, on every link (#7): on a _sync link too, so that the
    // partner's logic does not lengthen the path through this ALU. It costs no
    // cycle: the register and T load on the same edge.
    // Without an interrupt that register is the accumulator (#171): racc loads
    // the same ula_out on the same edge, and holds it while TOM loops (its ALU
    // operation passes the accumulator, and no input comes in); the writer
    // leaves TOM only once the value was taken. An interrupt can leave TOM
    // mid-wait and change the accumulator, so with #ITRAD rD stays.
    generate
        if (TMB != 0) begin : g_toma_reg  // the burst's register, which TOM's word loads too (#262)
            assign toma_dado = b_word;
        end else if (TOM != 0 && ITRADD == 0) begin : g_toma_reg
            assign toma_dado = racc;
        end else if (TOM != 0) begin : g_toma_reg
            logic [NUBITS-1:0] rD = '0;
            always_ff @(posedge clk) if (ce) if (tom_offer) rD <= ula_out;
            assign toma_dado = rD;
        end else begin : g_toma_reg
            assign toma_dado = racc;
        end
    endgenerate

    assign uic_acc = racc;
    // JIZ / JNZ branch decision: acc_nz must reflect "accumulator is non-zero" across the
    // WHOLE word, not just bit 0. Using ula_out[0] alone made `while (x)` / `if (x)`
    // misbehave for any multi-bit value with a clear LSB (e.g. 2, 4, ...). The
    // OR-reduction gives true C truthiness; JIZ jumps iff the word is exactly zero.
    // It reads the ALU before the float normaliser (ula_fast): the normaliser is
    // the longest path, and asmcomp puts a NOP between a normalised operation and
    // a JIZ or JNZ right after it (asm_normnop), so the word tested is never one of them.
    //
    // #PIPELN option 1 (#237): the test comes from a short signal of the
    // instruction in execution when it is a load (the OR of its operand) or a
    // compare (its bit), and from the registered acc otherwise; asmcomp puts a
    // NOP before a JIZ/JNZ after any other producer (asm_normnop), so the acc
    // was written two instructions before and racc holds it.
    generate
        if ((PIPELN & 1) != 0) begin : g_jz_test
            assign acc_nz = (fj_ok) ? fj_nz : |racc;
        end else begin : g_jz_test
            assign acc_nz = |ula_fast;
        end
    endgenerate

    // the read index of LDI/ILI: with #PIPELN option 1 a load's operand or the adder,
    // or the registered acc (the same NOP rule)
    logic [NUBITS-1:0] ldi_idx;
    generate
        if ((PIPELN & 1) != 0) begin : g_ld_index
            assign ldi_idx = (fi_ok) ? fi_idx : racc;
        end else begin : g_ld_index
            assign ldi_idx = ula_fast;
        end
    endgenerate

    // Indirect Addressing --------------------------------------------------------

    logic              dec_wr;  // the write of the instruction in decode
    logic [MDATAW-1:0] dec_addr_rd;  // the read of the instruction in decode
    logic [MDATAW-1:0] dec_addr_wr;
    generate
        if ((STI | LDI | ILI | ISI) != 0) begin : g_mem_access
            mem_ctrl #(
                .NUBITS(NUBITS),
                .MDATAW(MDATAW),
                .FFTSIZ(FFTSIZ),
                .ILI(ILI),
                .ISI(ISI)
            ) ac (
                .sti(id_sti),
                .ldi(id_ldi),
                .fft(id_fft),
                .wr(id_wr),
                .ula(ula_out),
                .idx(ldi_idx),
                .base_addr(if_operand[MDATAW-1:0]),
                .stk_ofst(sp_data[MDATAW-1:0]),
                .mem_wr(dec_wr),
                .mem_addr_rd(dec_addr_rd),
                .mem_addr_wr(dec_addr_wr),
                .mem_data_wr(mem_data_wr)
            );
        end else begin : g_mem_access
            assign dec_wr      = id_wr;
            assign dec_addr_rd = if_operand[MDATAW-1:0];
            assign dec_addr_wr = if_operand[MDATAW-1:0];
            assign mem_data_wr = ula_out;
        end
    endgenerate

    // Bursts (#242, #260, docs/design/burst.md sections 8 and 10) ---------------
    // BOT p sends mem[a], ..., mem[a + N - 1] to port p, a word a clock; BIN p
    // writes the words port p gives, a word a clock, to mem[a], ..., mem[a + N -
    // 1]. Both wait in place meanwhile, as TOM and CAD do (prefetch), so they
    // never run at the same time, and a program with both has one controller:
    // one pointer, one counter, one set of the registers below. It is the
    // controller the array unit's operations (#18, docs/design/array-unit.md)
    // will reuse; b_in, the mode, is the first bit of the field they widen.
    //
    // The program puts N on the stack top and a in the acc (LOD N; P_LEA a;
    // BOT p or BIN p). In the burst's first cycle in decode the controller takes
    // them: a from ula_out, the value the acc takes on that edge, N from the
    // stack top. In each cycle after it raises b_snd, "a word this cycle":
    // - BOT reads the word at its pointer and raises out_en; a cycle later
    //   (b_out) the word, as the data memory gives it, goes to the output ports'
    //   data (io_out) in place of the ALU output. The ALU and the acc are not
    //   used: the acc keeps a.
    // - BIN raises req_in. The word goes as INN's goes: ior takes it on that
    //   edge, and a cycle later (b_out) the ALU passes it, BIN's operation being
    //   INN's, and it is written at the pointer, as SET would write it: no new
    //   multiplexer on the data path, only the pointer on the write address. So
    //   the pointer steps with b_out, not with b_snd, and holds the address of
    //   the word being written. The acc ends with the last word (a when N is 0).
    // The decisions are registers set the cycle before, while the burst is the
    // instruction in decode (it waits in place, so it is in the next one too):
    // b_snd, b_out and b_last, "this cycle sends the last word". BOT ends with
    // its last word; BIN a cycle later, when that word is written (b_last and no
    // b_snd), so that the next instruction reads it: N + 1 cycles for BOT, N + 2
    // for BIN, and 2 for either when N is 0. When it ends the fetch goes on and N
    // is popped, by the stack alone. The wait in place compares the opcode, as
    // TOM's and CAD's do (prefetch). A #PRACA pulse stops the burst, as it
    // empties the stacks; a word BOT read in that cycle still goes out with the
    // out_en io_ctrl registered for it, and the word BIN asked for in that cycle
    // is not written, as INC's write is dropped: the instruction at the restart
    // point may write the memory in that cycle. N of 0 or less moves nothing.
    // The counter has MDATAW+1 bits (NUBITS at most), enough for the whole data
    // memory: an N past that is taken modulo 2^width after the first cycle's
    // tests, as the ISS does.
    //
    // TMB k and CDB k (#262, burst.md section 11) are the link's: the same
    // operands, the link number as the operand. TMB reads at its pointer as BOT
    // and offers each word on toma_dado (a register, rD): the first by flipping
    // T and waiting until the partner took it; then, on a _sync link, the rest a
    // word a clock with toma_vld (BOT's stream), and on another each by T, as
    // the first. toma_fim marks the last word, and a #PRACA pulse on a _sync
    // link raises it with no word. CDB takes a word when T differs from C (and
    // flips C), or, on a _sync link past the first word, when the partner's
    // valid bit is up; the word comes in as CAD's (ior) and is written at the
    // pointer as BIN's. It stops at its N or at the partner's last word.
    //
    // Only what the program uses is built: the block with any burst; the read
    // address and io_out only with BOT or TMB, out_en with BOT; req_in with BIN,
    // the write address and its enable with BIN or CDB; TMB's register and bits
    // with TMB; each bit of the mode only when the program has bursts that
    // differ in it (writes the memory, is a link's). The mode
    // enters only out_en, req_in, the write and the end (b_go): the write must
    // know it, since b_out is still high in the cycle after a BOT, when the
    // next instruction may write the memory.
    localparam bit BOut = (BOT != 0), BIn = (BIN != 0), BTm = (TMB != 0), BCd = (CDB != 0);
    logic              b_wr;  // BIN or CDB writes a word this cycle
    logic [MDATAW-1:0] b_wa;  // at this address
    generate
        if (BOut || BIn || BTm || BCd) begin : g_burst
            // the counter's width
            localparam int BCW = (MDATAW + 1 < NUBITS) ? MDATAW + 1 : NUBITS;
            wire b_isbot = BOut && (if_opcode == OpBot);
            wire b_isbin = BIn && (if_opcode == OpBin);
            wire b_istmb = BTm && (if_opcode == OpTmb);
            wire b_iscdb = BCd && (if_opcode == OpCdb);
            wire b_dec = b_isbot | b_isbin | b_istmb | b_iscdb;  // a burst in decode
            logic b_in;  // the burst in decode or ending writes the memory: BIN or CDB
            logic b_lk;  // it is a link's: TMB or CDB
            logic b_run = 1'b0;  // past its first cycle
            logic b_last = 1'b0;  // this cycle sends the last word
            logic b_snd = 1'b0;  // this cycle sends (BOT, TMB's stream) or asks for (BIN) a word
            // this cycle BOT's or TMB's word is on mem_data_rd, BIN's or CDB's on ula_out
            logic b_out = 1'b0;
            logic [MDATAW-1:0] b_ptr = '0;
            logic [BCW   -1:0] b_cnt = '0;
            // the link bursts only (#262)
            logic b_wt = 1'b0;  // TMB: a word offered, waiting to be taken
            logic b_rdy = 1'b0;  // TMB: the word at the pointer is on mem_data_rd
            logic b_hs = 1'b0;  // the first word was taken: on a _sync link the rest stream
            // CDB takes no more words; either, with N of 0 or less, moves none
            logic b_stop = 1'b0;
            logic b_olast = 1'b0;  // TMB: the word on mem_data_rd is the stream's last
            if ((BOut || BTm) && (BIn || BCd)) begin : g_mode_in
                logic b_mode = 1'b0;
                always_ff @(posedge clk) if (ce) if (b_dec & ~b_run) b_mode <= b_isbin | b_iscdb;
                assign b_in = b_mode;
            end else begin : g_mode_in
                assign b_in = BIn || BCd;
            end
            if ((BOut || BIn) && (BTm || BCd)) begin : g_mode_lk
                logic b_mlk = 1'b0;
                always_ff @(posedge clk) if (ce) if (b_dec & ~b_run) b_mlk <= b_istmb | b_iscdb;
                assign b_lk = b_mlk;
            end else begin : g_mode_lk
                assign b_lk = BTm || BCd;
            end
            wire b_tm = b_lk & ~b_in;  // TMB
            wire b_cd = b_lk & b_in;  // CDB
            // TMB offers the word at its pointer (T flips) once it is on mem_data_rd;
            // CDB takes a word when T differs from C, or, on a _sync link once the
            // first word was taken, when the partner's valid bit is up
            assign b_tflip = b_run & b_tm & ~b_hs & ~b_wt & b_rdy & ~b_stop;
            wire c_tk = b_run & b_cd & ~b_stop & (b_tne | (b_hs & b_lsr & b_vld));
            assign b_cflip = c_tk & b_tne;
            assign b_ctk   = c_tk;
            // _sync: the writer's last-word bit with no word, a #PRACA pulse on it
            wire c_fnd = b_run & b_cd & ~b_stop & b_hs & b_lsr & b_fim & ~b_vld;
            logic r_vld, r_fim;  // TMB's valid and last-word bits (g_tm_out)
            wire b_str = b_out & b_run & b_tm & b_hs;  // a stream word on mem_data_rd
            wire g_port = b_run & b_last & ~(b_in & b_snd);
            wire g_tm = b_run & (b_stop | (b_wt & b_ack & (b_cnt == 1)) | (b_hs & r_vld & r_fim));
            wire g_cd = b_run & (b_stop | c_fnd);
            wire b_go = (b_lk) ? ((b_in) ? g_cd : g_tm) : g_port;  // the burst ends this cycle
            always_ff @(posedge clk)
                if (ce) begin
                    // as out_en, which io_ctrl registers whatever comes; BIN's and CDB's
                    // write is dropped by a #PRACA pulse
                    b_out <= (b_lk) ? (((b_in) ? c_tk : b_snd) & ~sp_clr) :
                                      (b_snd & ~(b_in & sp_clr));
                    b_olast <= b_snd & b_last;
                    if (sp_clr) begin
                        b_run  <= 1'b0;
                        b_snd  <= 1'b0;
                        b_wt   <= 1'b0;
                        b_hs   <= 1'b0;
                        b_stop <= 1'b0;
                        b_rdy  <= 1'b0;
                    end else if (b_dec) begin
                        if (!b_run) begin  // first cycle: take a and N
                            b_run <= 1'b1;
                            b_ptr <= ula_out[MDATAW-1:0];
                            b_cnt <= sp_data[BCW-1:0];
                            if (b_istmb | b_iscdb) begin
                                b_last <= 1'b0;
                                b_snd  <= 1'b0;
                                b_stop <= ($signed(sp_data) < 1);
                                b_wt   <= 1'b0;
                                b_hs   <= 1'b0;
                                b_rdy  <= 1'b0;
                            end else begin
                                b_last <= ($signed(sp_data) <= 1);
                                b_snd  <= ($signed(sp_data) >= 1);
                            end
                        end else if (!b_lk) begin  // BOT, BIN: a word, or none if N was 0
                            if (b_go) b_run <= 1'b0;
                            if (~b_in | b_out)
                                // BOT past the word it read, BIN past the word it wrote
                                b_ptr <= b_ptr + 1'b1;
                            b_cnt  <= b_cnt - 1'b1;
                            b_last <= (b_cnt <= 2);  // 2 or more here: unsigned
                            b_snd  <= ~b_last;
                        end else if (!b_in) begin  // TMB
                            if (b_go) b_run <= 1'b0;
                            if (!b_hs) begin  // a word offered and taken, as TOM's
                                if (b_wt) begin
                                    if (b_ack) begin
                                        b_wt  <= 1'b0;
                                        b_cnt <= b_cnt - 1'b1;
                                        b_ptr <= b_ptr + 1'b1;
                                        b_rdy <= 1'b0;
                                        if (b_lsw && b_cnt != 1) begin  // _sync: the rest stream
                                            b_hs   <= 1'b1;
                                            b_snd  <= 1'b1;
                                            b_last <= (b_cnt == 2);
                                        end
                                    end
                                end else if (b_tflip) b_wt <= 1'b1;
                                else b_rdy <= 1'b1;
                            end else if (b_snd) begin  // the stream: a word a clock, as BOT's
                                b_ptr  <= b_ptr + 1'b1;
                                b_cnt  <= b_cnt - 1'b1;
                                b_last <= (b_cnt <= 2);
                                b_snd  <= ~b_last;
                            end
                        end else begin  // CDB
                            if (b_go) b_run <= 1'b0;
                            if (b_out) b_ptr <= b_ptr + 1'b1;  // past the word it wrote
                            if (c_tk) begin
                                b_cnt <= b_cnt - 1'b1;
                                if (b_tne & b_lsr) b_hs <= 1'b1;
                                if (b_fim | (b_cnt == 1)) b_stop <= 1'b1;
                            end
                        end
                    end
                end
            // the words TMB offers: a register, loaded when T flips and with each
            // word of the stream, and with TOM's word in the cycle T flips (g_toma_reg)
            if (BTm) begin : g_tm_out
                logic [NUBITS-1:0] rD = '0;
                logic              rVld = 1'b0;
                logic              rFim = 1'b0;
                always_ff @(posedge clk)
                    if (ce) begin
                        if (rst) begin
                            rVld <= 1'b0;
                            rFim <= 1'b0;
                            // a #PRACA pulse: on a _sync link, the last word
                        end else if (sp_clr) begin
                            rVld <= 1'b0;
                            if (b_run & b_tm & b_lsw) rFim <= 1'b1;
                        end else begin
                            rVld <= b_str;
                            if (b_str) rFim <= b_olast;
                            else if (b_tflip) rFim <= (b_cnt == 1);
                            else if (tom_offer) rFim <= 1'b0;
                        end
                        if (b_tflip | b_str) rD <= mem_data_rd;
                        else if (tom_offer) rD <= ula_out;
                    end
                assign r_vld    = rVld;
                assign r_fim    = rFim;
                assign b_word   = rD;
                assign toma_vld = rVld;
                assign toma_fim = rFim;
            end else begin : g_tm_out
                assign r_vld    = 1'b0;
                assign r_fim    = 1'b0;
                assign b_word   = '0;
                assign toma_vld = 1'b0;
                assign toma_fim = 1'b0;
            end
            assign b_pop    = b_dec & b_go;
            assign burst_go = b_go;
            assign b_send   = b_snd & ~b_in & ~b_lk;
            assign b_req    = b_snd & b_in & ~b_lk;
            assign b_wr     = b_out & b_in;
            assign b_wa     = b_ptr;
            // with both bursts the selects need not know the mode: during a BIN the
            // word read at the pointer goes nowhere (the ALU passes ior), and the
            // pins' word goes nowhere either (out_en is low), so the read side is
            // BOT's as it was; TMB reads at its pointer while it runs
            if (BOut || BTm) begin : g_rd_side
                assign mem_addr_rd = (b_snd | (b_run & b_tm)) ? b_ptr : dec_addr_rd;
                assign io_out = (b_out) ? mem_data_rd : racc;
            end else begin : g_rd_side
                assign mem_addr_rd = dec_addr_rd;
                assign io_out = racc;
            end
        end else begin : g_burst
            assign b_send      = 1'b0;
            assign b_req       = 1'b0;
            assign b_pop       = 1'b0;
            assign burst_go    = 1'b0;
            assign b_wr        = 1'b0;
            assign b_wa        = '0;
            assign b_tflip     = 1'b0;
            assign b_cflip     = 1'b0;
            assign b_ctk       = 1'b0;
            assign b_word      = '0;
            assign toma_vld    = 1'b0;
            assign toma_fim    = 1'b0;
            assign mem_addr_rd = dec_addr_rd;
            assign io_out      = racc;
        end
    endgenerate

    // INC k writes k + 1 the cycle after its decode, when the ALU has it on
    // ula_out, the data every write takes. By then the operand in decode is the
    // next instruction's, so k is kept a cycle (inc_a) and takes the write
    // address. The next instruction must not write the data memory, nor read k
    // (its read leaves on the edge that writes k): asmcomp holds a program to
    // that, so the port needs no arbiter and the read no bypass (#203). A #PRACA
    // pulse while INC is in decode sends the fetch to the restart point, whose
    // instruction asmcomp cannot hold to that rule: the pulse drops the INC's
    // write, as it drops the push and pop of the instruction in decode (#188).
    localparam bit IncItr = (ITRADD > 0);
    generate
        if ((INC | P_INC) != 0) begin : g_inc_wr
            // 0 from power-up: at 1, the first clock edge would write the data
            // memory before the synchronous reset clears it
            logic inc_w = 1'b0;
            always_ff @(posedge clk)
                if (ce)
                    if (rst) inc_w <= 1'b0;
                    else inc_w <= id_inc & ~(IncItr & itr);
            logic [MDATAW-1:0] inc_a;
            always_ff @(posedge clk) if (ce) inc_a <= if_operand[MDATAW-1:0];
            assign mem_wr      = dec_wr | inc_w | b_wr;
            assign mem_addr_wr = (b_wr) ? b_wa : (inc_w) ? inc_a : dec_addr_wr;
        end else begin : g_inc_wr
            assign mem_wr      = dec_wr | b_wr;
            assign mem_addr_wr = (b_wr) ? b_wa : dec_addr_wr;
        end
    endgenerate

    // I/O Control ----------------------------------------------------------------

    generate
        if ((INN | F_INN | P_INN | PF_INN | OUT | BOT | BIN) != 0) begin : g_io_ports
            io_ctrl #(
                .NBOPER(NBOPER),
                .NBIOIN(NBIOIN),
                .NBIOOU(NBIOOU),
                .INN(   INN | BIN),
                .F_INN(F_INN),
                .P_INN(P_INN),
                .PF_INN(PF_INN),
                .OUT(   OUT | BOT)
            ) io (
                .clk(clk),
                .ce(ce),
                .rst(rst),
                .req_in(id_req_in | b_req),
                .out_en(id_out_en | b_send),
                .opnd(if_operand),
                .en_in(req_in),
                .addr_in(addr_in),
                .en_out(out_en),
                .addr_out(addr_out)
            );
        end else begin : g_io_ports
            assign req_in   = 1'b0;
            assign out_en   = 1'b0;
            assign addr_in  = '0;
            assign addr_out = '0;
        end
    endgenerate

endmodule
