// A memory of 5 words with addresses that reach 7 and 15, for vhdl_all.sh: the
// VHDL must keep the 5 words and not stop when an address goes past them.
module edge5 (
    input clk,
    input wr,
    input [2:0] a,
    input [3:0] wa,
    input [7:0] d,
    output reg [7:0] q = 0
);
    reg [7:0] mem[0:4];
    always @(posedge clk) begin
        if (wr) mem[wa] <= d;
        q <= mem[a];
    end
endmodule
