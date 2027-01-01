// The experiment of docs/design/lean-circuit.md (2026-12-28):
// Compilers/CMMComp/Tests/proc_sim written by hand with no processor. One float
// multiplier, one adder and one normaliser, those of SAPHO/ula.sv (#FROUND 0),
// so that the results are the processor's bit for bit. r1..r7 are a circular
// buffer (r0 is x, then xl): the seven copies are gone. Needs SAPHO/ula.sv,
// ene_rom.v, ram_ar.v and the first 512 lines of proc_sim_data.mif as ene.mif.
module proc_sim_fsm (
    input clk,
    rst,
    input signed [22:0] in,
    output signed [22:0] out,
    output [0:0] req_in,
    output [1:0] out_en
);
    localparam [22:0] FZERO = {1'b0, 6'b100000, 16'b0};
    localparam [ 5:0] RD1   = 0, RD2 = 1, XW = 2, CLR = 63;
    reg [5:0] st;
    reg [2:0] base;
    reg vld;
    reg [22:0] A, B, M;

    // microprograma ----------------------------------------------------------
    reg [22:0] c;
    reg [ 2:0] ri;
    reg mul, wA, wB, wM, wR, sB, sub;
    always @(*) begin
        c   = 23'bx;
        ri  = 0;
        mul = 0;
        wA  = 0;
        wB  = 0;
        wM  = 0;
        wR  = 0;
        sB  = 0;
        sub = 0;
        case (st)
            3: begin
                mul = 1;
                wM  = 1;
                ri  = 0;
                c   = 23'b01110101111101000000000;
            end  // x*1000
            // 4: out 0
            5: begin
                mul = 1;
                wM  = 1;
                ri  = 2;
                c   = 23'b01011101000000110111110;
            end
            6:       wA = 1;
            7: begin
                mul = 1;
                wM  = 1;
                ri  = 3;
                c   = 23'b01011111101011000010001;
            end
            8:       wA = 1;
            9: begin
                mul = 1;
                wM  = 1;
                ri  = 4;
                c   = 23'b01011111101111011010011;
            end
            10:      wA = 1;
            11: begin
                mul = 1;
                wM  = 1;
                ri  = 6;
                c   = 23'b01011101001110000001111;
            end
            12:      wA = 1;
            13: begin
                mul = 1;
                wB  = 1;
                ri  = 1;
                c   = 23'b01010011011011110000000;
            end
            14: begin
                mul = 1;
                wM  = 1;
                ri  = 5;
                c   = 23'b01011011001000100110100;
            end
            15: begin
                sB = 1;
                wB = 1;
            end
            16: begin
                mul = 1;
                wM  = 1;
                ri  = 7;
                c   = 23'b01011011000001110110000;
            end
            17: begin
                sB = 1;
                wB = 1;
            end
            18: begin
                sub = 1;
                wR  = 1;
                ri  = 0;
            end  // xl
            19: begin
                mul = 1;
                wA  = 1;
                ri  = 0;
                c   = 23'b01010111011010111011101;
            end
            20: begin
                mul = 1;
                wM  = 1;
                ri  = 1;
                c   = 23'b01011011101101010111010;
            end
            21:      wA = 1;
            22: begin
                mul = 1;
                wM  = 1;
                ri  = 2;
                c   = 23'b01011101100000111110010;
            end
            23:      wA = 1;
            24: begin
                mul = 1;
                wM  = 1;
                ri  = 3;
                c   = 23'b01011011101010001100001;
            end
            25:      wA = 1;
            26: begin
                mul = 1;
                wB  = 1;
                ri  = 4;
                c   = 23'b01011011101100110110100;
            end
            27: begin
                mul = 1;
                wM  = 1;
                ri  = 5;
                c   = 23'b01011101100000110001001;
            end
            28: begin
                sB = 1;
                wB = 1;
            end
            29: begin
                mul = 1;
                wM  = 1;
                ri  = 6;
                c   = 23'b01011011101011110101000;
            end
            30: begin
                sB = 1;
                wB = 1;
            end
            31: begin
                mul = 1;
                wM  = 1;
                ri  = 7;
                c   = 23'b01010111011000000100001;
            end
            32: begin
                sB = 1;
                wB = 1;
            end
            33: begin
                sub = 1;
                wR  = 1;
                ri  = 7;
            end  // y, no lugar de r7
            34: begin
                mul = 1;
                wM  = 1;
                ri  = 7;
                c   = 23'b01110101111101000000000;
            end  // y*1000
            // 35: out 1
            XW:      wR = 1;
            default: ;
        endcase
    end

    // controle ---------------------------------------------------------------
    always @(posedge clk)
        if (rst) begin
            st   <= CLR;
            base <= 0;
        end else
            case (st)
                CLR: begin
                    base <= base + 1;
                    if (base == 7) st <= RD1;
                end
                RD1: begin
                    vld <= in < 23'sd300;
                    st  <= (in < 23'sd300) ? RD2 : XW;
                end
                35: begin
                    st   <= RD1;
                    base <= base - 1;
                end
                default: st <= st + 1;
            endcase

    // dados --------------------------------------------------------------------
    wire [22:0] ene;
    ene_rom rom (
        clk,
        in[8:0],
        ene
    );
    wire [22:0] x = vld ? ene : FZERO;
    wire [ 2:0] ra = base + ri;
    wire [22:0] rq, n;
    ram_ar #(23, 3) rm (
        clk,
        st == CLR | wR,
        ra,
        ra,
        (st == CLR) ? FZERO : (st == XW) ? x : n,
        rq
    );
    wire [25-1:0] pm, ps;
    wire signed [5:0] e;
    wire sb, ss;
    wire [15:0] mb, ms;
    ula_fmlt #(16, 6, 0, 0) mlt (
        c,
        rq,
        pm
    );
    ula_denorm #(16, 6, 0) den (
        1'b0,
        sub,
        sB ? B : A,
        sub ? B : M,
        e,
        sb,
        ss,
        mb,
        ms
    );
    ula_fadd #(16, 6, 0, 0) add (
        e,
        sb,
        ss,
        mb,
        ms,
        ps
    );
    ula_norm #(16, 6, 0, 0, 1, 0) nrm (
        mul ? pm : ps,
        25'b0,
        1'b0,
        n
    );
    always @(posedge clk) begin
        if (st == XW) A <= x;
        else if (wA) A <= n;
        if (wB) B <= n;
        if (wM) M <= n;
    end
    ula_f2i #(16, 6, 0, 0) f2i (
        .in(M),
        .out(out),
        .x_mag(23'b0)
    );
    assign req_in = st == RD1 | st == RD2;
    assign out_en = {st == 35, st == 4};
endmodule
