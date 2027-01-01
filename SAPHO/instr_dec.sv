// ----------------------------------------------------------------------------
// instruction decoder -- opcode -> ALU operation and control lines ------------
// ----------------------------------------------------------------------------
//
// The decode table below is the whole decoder: one row per opcode, numbered as
// in Compilers/common/isa.tsv (Scripts/check_isa.py holds the two in step).
// Every row is a term with the parameter of its mnemonic in it, which asmcomp
// sets to 1 only for the opcodes the program uses: an unused row is a constant
// 0 and builds nothing, so the decoder grows with the program, like the rest
// of the ALU, in the same form as the ALU's output mux (an OR of guarded
// terms, 2026-10-17; it was a case inside a function, the form measured at
// 76 -> 31 ALUTs against the hand-expanded one before it: Quartus, the
// decoder of sapho_all, 2026-09-25, commit 8504a310). The register after the
// table keeps it out of a ROM: constant outputs inside a clocked block are the
// pattern tools map to one.

module instr_dec #(
    parameter int NBOPCO = 7,  // number of opcode bits

    // one per mnemonic, set to 1 by asmcomp when the program uses it

    // memory and stack
    parameter int LOD   = 0,
    parameter int P_LOD = 0,
    parameter int LDI   = 0,
    parameter int ILI   = 0,
    parameter int SET   = 0,
    parameter int SET_P = 0,
    parameter int STI   = 0,
    parameter int ISI   = 0,
    parameter int PSH   = 0,
    parameter int POP   = 0,

    // I/O
    parameter int INN    = 0,
    parameter int F_INN  = 0,
    parameter int P_INN  = 0,
    parameter int PF_INN = 0,
    parameter int OUT    = 0,

    // int arithmetic
    parameter int ADD   = 0,
    parameter int S_ADD = 0,
    parameter int MLT   = 0,
    parameter int S_MLT = 0,
    parameter int DIV   = 0,
    parameter int S_DIV = 0,
    parameter int MOD   = 0,
    parameter int S_MOD = 0,
    parameter int SGN   = 0,
    parameter int S_SGN = 0,

    // float arithmetic
    parameter int F_ADD  = 0,
    parameter int SF_ADD = 0,
    parameter int F_SU1  = 0,
    parameter int F_SU2  = 0,
    parameter int SF_SU1 = 0,
    parameter int SF_SU2 = 0,
    parameter int F_MLT  = 0,
    parameter int SF_MLT = 0,
    parameter int F_DIV  = 0,
    parameter int SF_DIV = 0,
    parameter int F_SGN  = 0,
    parameter int SF_SGN = 0,
    parameter int F_SCL  = 0,
    parameter int SF_SCL = 0,

    // int unary
    parameter int NEG     = 0,
    parameter int NEG_M   = 0,
    parameter int P_NEG_M = 0,
    parameter int ABS     = 0,
    parameter int ABS_M   = 0,
    parameter int P_ABS_M = 0,
    parameter int PST     = 0,
    parameter int PST_M   = 0,
    parameter int P_PST_M = 0,
    parameter int NRM     = 0,
    parameter int NRM_M   = 0,
    parameter int P_NRM_M = 0,
    parameter int INV     = 0,
    parameter int INV_M   = 0,
    parameter int P_INV_M = 0,
    parameter int LIN     = 0,
    parameter int LIN_M   = 0,
    parameter int P_LIN_M = 0,

    // float unary
    parameter int F_NEG    = 0,
    parameter int F_NEG_M  = 0,
    parameter int PF_NEG_M = 0,
    parameter int F_ABS    = 0,
    parameter int F_ABS_M  = 0,
    parameter int PF_ABS_M = 0,
    parameter int F_PST    = 0,
    parameter int F_PST_M  = 0,
    parameter int PF_PST_M = 0,
    parameter int F_ROT    = 0,
    parameter int XPO      = 0,
    parameter int XPO_M    = 0,

    // conversions
    parameter int I2F     = 0,
    parameter int I2F_M   = 0,
    parameter int P_I2F_M = 0,
    parameter int F2I     = 0,
    parameter int F2I_M   = 0,
    parameter int P_F2I_M = 0,

    // logic
    parameter int AND   = 0,
    parameter int S_AND = 0,
    parameter int ORR   = 0,
    parameter int S_ORR = 0,
    parameter int XOR   = 0,
    parameter int S_XOR = 0,
    parameter int LAN   = 0,
    parameter int S_LAN = 0,
    parameter int LOR   = 0,
    parameter int S_LOR = 0,

    // comparisons
    parameter int LES    = 0,
    parameter int S_LES  = 0,
    parameter int GRE    = 0,
    parameter int S_GRE  = 0,
    parameter int EQU    = 0,
    parameter int S_EQU  = 0,
    parameter int F_LES  = 0,
    parameter int SF_LES = 0,
    parameter int F_GRE  = 0,
    parameter int SF_GRE = 0,

    // shifts
    parameter int SHL   = 0,
    parameter int S_SHL = 0,
    parameter int SHR   = 0,
    parameter int S_SHR = 0,
    parameter int SRS   = 0,
    parameter int S_SRS = 0,
    parameter int INC   = 0,
    parameter int P_INC = 0,
    parameter int QUO   = 0,
    parameter int REM   = 0,
    parameter int F_QUO = 0,
    parameter int MLH   = 0,
    parameter int S_MLH = 0,
    parameter int BOT   = 0,
    parameter int BIN   = 0,
    parameter int TMB   = 0,
    parameter int CDB   = 0
) (
    input logic              clk,
    input logic              ce,
    input logic              rst,
    input logic [NBOPCO-1:0] opcode,

    output logic push,
    output logic pop,

    output logic [5:0] ula_op,

    output logic mem_wr,
    output logic req_in,
    output logic out_en,
    output logic ldi,
    output logic sti,
    output logic fft,
    output logic inc      // an INC or P_INC in decode (#203)
);

    // {ula_op, push, pop, mem_wr, req_in, out_en, ldi, sti, fft}: one term per
    // opcode, OR-ed. A term is its row when the opcode matches, 0 otherwise, and
    // an opcode the program does not use builds no term (a constant 0): the ULA's
    // form (ula_mux), so the decoder grows with the program and no input is a
    // don't care (docs/design/README.md). All 0 = pass-acc, no push, no pop, no
    // write.
    // The rows compare the opcode with 7-bit constants (7'd...), not with
    // NBOPCO-bit ones: the opcode field is 7 bits everywhere (#173), so any other
    // NBOPCO stops the elaboration here (#185).
    generate
        if (NBOPCO != 7) begin : gen_nbopco_check
            instr_dec_NBOPCO_must_be_7 nbopco_rule ();
        end
    endgenerate

    // One row per operation, in columns the formatter would undo.
    // verilog_format: off
    // memory and stack
    wire [13:0] d1   = (LOD      != 0 && opcode == 7'd1  ) ? {6'd1 , 8'b0000_0000} : '0;
    wire [13:0] d2   = (P_LOD    != 0 && opcode == 7'd2  ) ? {6'd1 , 8'b1000_0000} : '0;
    wire [13:0] d3   = (LDI      != 0 && opcode == 7'd3  ) ? {6'd1 , 8'b0000_0100} : '0;
    wire [13:0] d4   = (ILI      != 0 && opcode == 7'd4  ) ? {6'd1 , 8'b0000_0101} : '0;
    wire [13:0] d5   = (SET      != 0 && opcode == 7'd5  ) ? {6'd0 , 8'b0010_0000} : '0;
    wire [13:0] d6   = (SET_P    != 0 && opcode == 7'd6  ) ? {6'd1 , 8'b0110_0000} : '0;
    wire [13:0] d7   = (STI      != 0 && opcode == 7'd7  ) ? {6'd0 , 8'b0110_0010} : '0;
    wire [13:0] d8   = (ISI      != 0 && opcode == 7'd8  ) ? {6'd0 , 8'b0110_0011} : '0;
    wire [13:0] d9   = (PSH      != 0 && opcode == 7'd9  ) ? {6'd0 , 8'b1000_0000} : '0;
    wire [13:0] d10  = (POP      != 0 && opcode == 7'd10 ) ? {6'd1 , 8'b0100_0000} : '0;
    // I/O
    wire [13:0] d11  = (INN      != 0 && opcode == 7'd11 ) ? {6'd0 , 8'b0001_0000} : '0;
    wire [13:0] d12  = (F_INN    != 0 && opcode == 7'd12 ) ? {6'd25, 8'b0001_0000} : '0;
    wire [13:0] d13  = (P_INN    != 0 && opcode == 7'd13 ) ? {6'd0 , 8'b1001_0000} : '0;
    wire [13:0] d14  = (PF_INN   != 0 && opcode == 7'd14 ) ? {6'd25, 8'b1001_0000} : '0;
    wire [13:0] d15  = (OUT      != 0 && opcode == 7'd15 ) ? {6'd0 , 8'b0000_1000} : '0;
    // int arithmetic
    // A division only starts its divider (DIV, MOD and their stack forms run ALU
    // operation 0, F_DIV and SF_DIV 52: both keep the accumulator); QUO, REM and
    // F_QUO, at the end of the sequence, read the result (#113)
    wire [13:0] d23  = (ADD      != 0 && opcode == 7'd23 ) ? {6'd2 , 8'b0000_0000} : '0;
    wire [13:0] d24  = (S_ADD    != 0 && opcode == 7'd24 ) ? {6'd2 , 8'b0100_0000} : '0;
    wire [13:0] d25  = (MLT      != 0 && opcode == 7'd25 ) ? {6'd4 , 8'b0000_0000} : '0;
    wire [13:0] d26  = (S_MLT    != 0 && opcode == 7'd26 ) ? {6'd4 , 8'b0100_0000} : '0;
    wire [13:0] d27  = (DIV      != 0 && opcode == 7'd27 ) ? {6'd0 , 8'b0000_0000} : '0;
    wire [13:0] d28  = (S_DIV    != 0 && opcode == 7'd28 ) ? {6'd0 , 8'b0100_0000} : '0;
    wire [13:0] d29  = (MOD      != 0 && opcode == 7'd29 ) ? {6'd0 , 8'b0000_0000} : '0;
    wire [13:0] d30  = (S_MOD    != 0 && opcode == 7'd30 ) ? {6'd0 , 8'b0100_0000} : '0;
    wire [13:0] d31  = (SGN      != 0 && opcode == 7'd31 ) ? {6'd9 , 8'b0000_0000} : '0;
    wire [13:0] d32  = (S_SGN    != 0 && opcode == 7'd32 ) ? {6'd9 , 8'b0100_0000} : '0;
    // float arithmetic
    wire [13:0] d33  = (F_ADD    != 0 && opcode == 7'd33 ) ? {6'd3 , 8'b0000_0000} : '0;
    wire [13:0] d34  = (SF_ADD   != 0 && opcode == 7'd34 ) ? {6'd3 , 8'b0100_0000} : '0;
    wire [13:0] d35  = (F_SU1    != 0 && opcode == 7'd35 ) ? {6'd47, 8'b0000_0000} : '0;
    wire [13:0] d36  = (F_SU2    != 0 && opcode == 7'd36 ) ? {6'd48, 8'b0000_0000} : '0;
    wire [13:0] d37  = (SF_SU1   != 0 && opcode == 7'd37 ) ? {6'd47, 8'b0100_0000} : '0;
    wire [13:0] d38  = (SF_SU2   != 0 && opcode == 7'd38 ) ? {6'd48, 8'b0100_0000} : '0;
    wire [13:0] d39  = (F_MLT    != 0 && opcode == 7'd39 ) ? {6'd5 , 8'b0000_0000} : '0;
    wire [13:0] d40  = (SF_MLT   != 0 && opcode == 7'd40 ) ? {6'd5 , 8'b0100_0000} : '0;
    wire [13:0] d41  = (F_DIV    != 0 && opcode == 7'd41 ) ? {6'd52, 8'b0000_0000} : '0;
    wire [13:0] d42  = (SF_DIV   != 0 && opcode == 7'd42 ) ? {6'd52, 8'b0100_0000} : '0;
    wire [13:0] d43  = (F_SGN    != 0 && opcode == 7'd43 ) ? {6'd10, 8'b0000_0000} : '0;
    wire [13:0] d44  = (SF_SGN   != 0 && opcode == 7'd44 ) ? {6'd10, 8'b0100_0000} : '0;
    wire [13:0] d45  = (F_SCL    != 0 && opcode == 7'd45 ) ? {6'd49, 8'b0000_0000} : '0;
    wire [13:0] d46  = (SF_SCL   != 0 && opcode == 7'd46 ) ? {6'd49, 8'b0100_0000} : '0;
    // int unary
    wire [13:0] d47  = (NEG      != 0 && opcode == 7'd47 ) ? {6'd11, 8'b0000_0000} : '0;
    wire [13:0] d48  = (NEG_M    != 0 && opcode == 7'd48 ) ? {6'd12, 8'b0000_0000} : '0;
    wire [13:0] d49  = (P_NEG_M  != 0 && opcode == 7'd49 ) ? {6'd12, 8'b1000_0000} : '0;
    wire [13:0] d50  = (ABS      != 0 && opcode == 7'd50 ) ? {6'd15, 8'b0000_0000} : '0;
    wire [13:0] d51  = (ABS_M    != 0 && opcode == 7'd51 ) ? {6'd16, 8'b0000_0000} : '0;
    wire [13:0] d52  = (P_ABS_M  != 0 && opcode == 7'd52 ) ? {6'd16, 8'b1000_0000} : '0;
    wire [13:0] d53  = (PST      != 0 && opcode == 7'd53 ) ? {6'd19, 8'b0000_0000} : '0;
    wire [13:0] d54  = (PST_M    != 0 && opcode == 7'd54 ) ? {6'd20, 8'b0000_0000} : '0;
    wire [13:0] d55  = (P_PST_M  != 0 && opcode == 7'd55 ) ? {6'd20, 8'b1000_0000} : '0;
    wire [13:0] d56  = (NRM      != 0 && opcode == 7'd56 ) ? {6'd23, 8'b0000_0000} : '0;
    wire [13:0] d57  = (NRM_M    != 0 && opcode == 7'd57 ) ? {6'd24, 8'b0000_0000} : '0;
    wire [13:0] d58  = (P_NRM_M  != 0 && opcode == 7'd58 ) ? {6'd24, 8'b1000_0000} : '0;
    wire [13:0] d59  = (INV      != 0 && opcode == 7'd59 ) ? {6'd32, 8'b0000_0000} : '0;
    wire [13:0] d60  = (INV_M    != 0 && opcode == 7'd60 ) ? {6'd33, 8'b0000_0000} : '0;
    wire [13:0] d61  = (P_INV_M  != 0 && opcode == 7'd61 ) ? {6'd33, 8'b1000_0000} : '0;
    wire [13:0] d62  = (LIN      != 0 && opcode == 7'd62 ) ? {6'd36, 8'b0000_0000} : '0;
    wire [13:0] d63  = (LIN_M    != 0 && opcode == 7'd63 ) ? {6'd37, 8'b0000_0000} : '0;
    wire [13:0] d64  = (P_LIN_M  != 0 && opcode == 7'd64 ) ? {6'd37, 8'b1000_0000} : '0;
    // float unary
    wire [13:0] d65  = (F_NEG    != 0 && opcode == 7'd65 ) ? {6'd13, 8'b0000_0000} : '0;
    wire [13:0] d66  = (F_NEG_M  != 0 && opcode == 7'd66 ) ? {6'd14, 8'b0000_0000} : '0;
    wire [13:0] d67  = (PF_NEG_M != 0 && opcode == 7'd67 ) ? {6'd14, 8'b1000_0000} : '0;
    wire [13:0] d68  = (F_ABS    != 0 && opcode == 7'd68 ) ? {6'd17, 8'b0000_0000} : '0;
    wire [13:0] d69  = (F_ABS_M  != 0 && opcode == 7'd69 ) ? {6'd18, 8'b0000_0000} : '0;
    wire [13:0] d70  = (PF_ABS_M != 0 && opcode == 7'd70 ) ? {6'd18, 8'b1000_0000} : '0;
    wire [13:0] d71  = (F_PST    != 0 && opcode == 7'd71 ) ? {6'd21, 8'b0000_0000} : '0;
    wire [13:0] d72  = (F_PST_M  != 0 && opcode == 7'd72 ) ? {6'd22, 8'b0000_0000} : '0;
    wire [13:0] d73  = (PF_PST_M != 0 && opcode == 7'd73 ) ? {6'd22, 8'b1000_0000} : '0;
    wire [13:0] d74  = (F_ROT    != 0 && opcode == 7'd74 ) ? {6'd46, 8'b0000_0000} : '0;
    wire [13:0] d75  = (XPO      != 0 && opcode == 7'd75 ) ? {6'd50, 8'b0000_0000} : '0;
    wire [13:0] d76  = (XPO_M    != 0 && opcode == 7'd76 ) ? {6'd51, 8'b0000_0000} : '0;
    // conversions
    wire [13:0] d77  = (I2F      != 0 && opcode == 7'd77 ) ? {6'd25, 8'b0000_0000} : '0;
    wire [13:0] d78  = (I2F_M    != 0 && opcode == 7'd78 ) ? {6'd26, 8'b0000_0000} : '0;
    wire [13:0] d79  = (P_I2F_M  != 0 && opcode == 7'd79 ) ? {6'd26, 8'b1000_0000} : '0;
    wire [13:0] d80  = (F2I      != 0 && opcode == 7'd80 ) ? {6'd27, 8'b0000_0000} : '0;
    wire [13:0] d81  = (F2I_M    != 0 && opcode == 7'd81 ) ? {6'd28, 8'b0000_0000} : '0;
    wire [13:0] d82  = (P_F2I_M  != 0 && opcode == 7'd82 ) ? {6'd28, 8'b1000_0000} : '0;
    // logic
    wire [13:0] d83  = (AND      != 0 && opcode == 7'd83 ) ? {6'd29, 8'b0000_0000} : '0;
    wire [13:0] d84  = (S_AND    != 0 && opcode == 7'd84 ) ? {6'd29, 8'b0100_0000} : '0;
    wire [13:0] d85  = (ORR      != 0 && opcode == 7'd85 ) ? {6'd30, 8'b0000_0000} : '0;
    wire [13:0] d86  = (S_ORR    != 0 && opcode == 7'd86 ) ? {6'd30, 8'b0100_0000} : '0;
    wire [13:0] d87  = (XOR      != 0 && opcode == 7'd87 ) ? {6'd31, 8'b0000_0000} : '0;
    wire [13:0] d88  = (S_XOR    != 0 && opcode == 7'd88 ) ? {6'd31, 8'b0100_0000} : '0;
    wire [13:0] d89  = (LAN      != 0 && opcode == 7'd89 ) ? {6'd34, 8'b0000_0000} : '0;
    wire [13:0] d90  = (S_LAN    != 0 && opcode == 7'd90 ) ? {6'd34, 8'b0100_0000} : '0;
    wire [13:0] d91  = (LOR      != 0 && opcode == 7'd91 ) ? {6'd35, 8'b0000_0000} : '0;
    wire [13:0] d92  = (S_LOR    != 0 && opcode == 7'd92 ) ? {6'd35, 8'b0100_0000} : '0;
    // comparisons
    wire [13:0] d93  = (LES      != 0 && opcode == 7'd93 ) ? {6'd38, 8'b0000_0000} : '0;
    wire [13:0] d94  = (S_LES    != 0 && opcode == 7'd94 ) ? {6'd38, 8'b0100_0000} : '0;
    wire [13:0] d95  = (GRE      != 0 && opcode == 7'd95 ) ? {6'd40, 8'b0000_0000} : '0;
    wire [13:0] d96  = (S_GRE    != 0 && opcode == 7'd96 ) ? {6'd40, 8'b0100_0000} : '0;
    wire [13:0] d97  = (EQU      != 0 && opcode == 7'd97 ) ? {6'd42, 8'b0000_0000} : '0;
    wire [13:0] d98  = (S_EQU    != 0 && opcode == 7'd98 ) ? {6'd42, 8'b0100_0000} : '0;
    wire [13:0] d99  = (F_LES    != 0 && opcode == 7'd99 ) ? {6'd39, 8'b0000_0000} : '0;
    wire [13:0] d100 = (SF_LES   != 0 && opcode == 7'd100) ? {6'd39, 8'b0100_0000} : '0;
    wire [13:0] d101 = (F_GRE    != 0 && opcode == 7'd101) ? {6'd41, 8'b0000_0000} : '0;
    wire [13:0] d102 = (SF_GRE   != 0 && opcode == 7'd102) ? {6'd41, 8'b0100_0000} : '0;
    // shifts
    wire [13:0] d103 = (SHL      != 0 && opcode == 7'd103) ? {6'd43, 8'b0000_0000} : '0;
    wire [13:0] d104 = (S_SHL    != 0 && opcode == 7'd104) ? {6'd43, 8'b0100_0000} : '0;
    wire [13:0] d105 = (SHR      != 0 && opcode == 7'd105) ? {6'd44, 8'b0000_0000} : '0;
    wire [13:0] d106 = (S_SHR    != 0 && opcode == 7'd106) ? {6'd44, 8'b0100_0000} : '0;
    wire [13:0] d107 = (SRS      != 0 && opcode == 7'd107) ? {6'd45, 8'b0000_0000} : '0;
    wire [13:0] d108 = (S_SRS    != 0 && opcode == 7'd108) ? {6'd45, 8'b0100_0000} : '0;
    // in place: the ADD of the data word and 1, which core.sv puts in the
    // accumulator; the write comes a cycle later, from core.sv (#203)
    wire [13:0] d109 = (INC      != 0 && opcode == 7'd109) ? {6'd2 , 8'b0000_0000} : '0;
    wire [13:0] d110 = (P_INC    != 0 && opcode == 7'd110) ? {6'd2 , 8'b1000_0000} : '0;
    // the read of a division's result, the last word of its sequence (#113): the
    // ALU operation of the divider it reads
    wire [13:0] d111 = (QUO      != 0 && opcode == 7'd111) ? {6'd6 , 8'b0000_0000} : '0;
    wire [13:0] d112 = (REM      != 0 && opcode == 7'd112) ? {6'd8 , 8'b0000_0000} : '0;
    wire [13:0] d113 = (F_QUO    != 0 && opcode == 7'd113) ? {6'd7 , 8'b0000_0000} : '0;
    // the high word of a product (#241)
    wire [13:0] d114 = (MLH      != 0 && opcode == 7'd114) ? {6'd53, 8'b0000_0000} : '0;
    // the burst in (#260): the controller drives the reads, the write and the
    // pop; the ALU passes the port's word as INN's operation does (op 0)
    wire [13:0] d117 = (BIN      != 0 && opcode == 7'd117) ? {6'd0 , 8'b0000_0000} : '0;
    wire [13:0] d118 = (TMB      != 0 && opcode == 7'd118) ? {6'd0 , 8'b0000_0000} : '0;
    wire [13:0] d119 = (CDB      != 0 && opcode == 7'd119) ? {6'd0 , 8'b0000_0000} : '0;
    wire [13:0] d115 = (S_MLH    != 0 && opcode == 7'd115) ? {6'd53, 8'b0100_0000} : '0;
    // the burst out (#242): its controller (core.sv) drives the read, the output
    // enable and the pop itself, and the ALU keeps the acc, so the row is all 0
    wire [13:0] d116 = (BOT      != 0 && opcode == 7'd116) ? {6'd0 , 8'b0000_0000} : '0;
    // verilog_format: on

    logic [13:0] ctl;
    assign ctl = d1 | d2 | d3 | d4 | d5 | d6 | d7 | d8 | d9 | d10 | d11 | d12 |
                  d13 | d14 | d15 | d23 | d24 | d25 | d26 | d27 | d28 | d29 | d30 | d31 |
                  d32 | d33 | d34 | d35 | d36 | d37 | d38 | d39 | d40 | d41 | d42 | d43 |
                  d44 | d45 | d46 | d47 | d48 | d49 | d50 | d51 | d52 | d53 | d54 | d55 |
                  d56 | d57 | d58 | d59 | d60 | d61 | d62 | d63 | d64 | d65 | d66 | d67 |
                  d68 | d69 | d70 | d71 | d72 | d73 | d74 | d75 | d76 | d77 | d78 | d79 |
                  d80 | d81 | d82 | d83 | d84 | d85 | d86 | d87 | d88 | d89 | d90 | d91 |
                  d92 | d93 | d94 | d95 | d96 | d97 | d98 | d99 | d100 | d101 | d102 | d103 |
                  d104 | d105 | d106 | d107 | d108 | d109 | d110 | d111 | d112 | d113 |
                  d114 | d115 | d116 | d117 | d118 | d119;


    // mem_wr and req_in leave the processor as they are (the data memory's write
    // enable, the read of the input port's FIFO), and the instruction memory has
    // no reset: a SET in decode wrote memory during a reset, an INN popped a word
    // that was lost (#165). They are held at 0 in reset, a gate each. out_en is
    // registered with a reset in io_ctrl; push and pop act on a stack whose
    // pointer the reset already holds.
    logic mem_wr_d, req_in_d;
    assign {push, pop, mem_wr_d, req_in_d, out_en, ldi, sti, fft} = ctl[7:0];
    assign mem_wr = mem_wr_d & ~rst;
    assign req_in = req_in_d & ~rst;

    // INC and P_INC, held at 0 in reset as mem_wr: the write they lead to
    assign inc = ~rst & ((INC != 0 && opcode == 7'd109) ||  // INC
        (P_INC != 0 && opcode == 7'd110));  // P_INC

    // the ALU operation is registered; a synchronous reset to 0 = pass-acc is a
    // harmless NOP for the ALU while the rest of the pipeline is being reset
    always_ff @(posedge clk)
        if (ce)
            if (rst) ula_op <= 6'd0;
            else ula_op <= ctl[13:8];

endmodule
