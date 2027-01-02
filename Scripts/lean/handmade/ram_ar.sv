// a small memory read with no register, for the hand-made circuits
module ram_ar #(
    parameter int W = 16,
    parameter int A = 3
) (
    input clk,
    we,
    input [A-1:0] wa,
    ra,
    input [W-1:0] d,
    output [W-1:0] q
);
    reg [W-1:0] m[1<<A];
    always @(posedge clk) if (we) m[wa] <= d;
    assign q = m[ra];
endmodule
