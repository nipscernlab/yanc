// The experiment of docs/design/lean-circuit.md (2026-12-28): Scripts/lean/fir8
// written by hand with no processor, the eight products in parallel, a
// sample every 2 clocks.
module fir8_par (
    input clk,
    rst,
    input signed [15:0] in,
    output signed [15:0] out,
    output [0:0] req_in,
    output [0:0] out_en
);
    reg st;
    reg signed [15:0] x[0:7];
    integer i;
    always @(posedge clk)
        if (rst) begin
            st <= 0;
            for (i = 0; i < 8; i = i + 1) x[i] <= 0;
        end else begin
            st <= ~st;
            if (!st) begin
                x[0] <= in;
                for (i = 1; i < 8; i = i + 1) x[i] <= x[i-1];
            end
        end
    wire signed [15:0] s = 16'sd40*(x[3]+x[4]) + 16'sd22*(x[2]+x[5]) + 16'sd5*(x[1]+x[6]) - 16'sd3*(x[0]+x[7]);
    assign req_in = ~st & ~rst;
    assign out_en = st;
    assign out = s >>> 7;
endmodule
