// The experiment of docs/design/lean-circuit.md (2026-12-28): Scripts/lean/fir8
// written by hand with no processor, one multiplier, 10 clocks a sample.
// x[] is a circular buffer: the base moves, the words do not.
module fir8_fsm (
    input clk,
    rst,
    input signed [15:0] in,
    output signed [15:0] out,
    output [0:0] req_in,
    output [0:0] out_en
);
    reg [1:0] st;
    localparam CLR = 0, RD = 1, MAC = 2, OUT = 3;
    reg [2:0] k, base;
    reg signed [15:0] s;
    wire signed [15:0] xr;
    wire [2:0] a = base + k;
    reg signed [6:0] h;
    always @(*)
        case (k)
            0, 7: h = -3;
            1, 6: h = 5;
            2, 5: h = 22;
            default: h = 40;
        endcase
    ram_ar #(16, 3) xm (
        clk,
        st == CLR | st == RD,
        a,
        a,
        st == CLR ? 16'd0 : in,
        xr
    );
    always @(posedge clk)
        if (rst) begin
            st <= CLR;
            k <= 0;
            base <= 0;
        end else begin
            case (st)
                CLR: begin
                    k <= k + 1;
                    if (k == 7) st <= RD;
                end
                RD: st <= MAC;
                MAC: begin
                    k <= k + 1;
                    if (k == 7) st <= OUT;
                end
                OUT: begin
                    st   <= RD;
                    base <= base - 1;
                end
            endcase
        end
    always @(posedge clk)
        if (st == RD) s <= 0;
        else if (st == MAC) s <= s + h * xr;
    assign req_in = st==RD;
    assign out_en = st==OUT;
    assign out    = s >>> 7;
endmodule
