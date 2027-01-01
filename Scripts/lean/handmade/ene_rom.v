// the table of proc_sim (512 words of 23 bits), for proc_sim_fsm.v: ene.mif is
// the first 512 lines of the proc_sim_data.mif that yanc writes
module ene_rom (
    input clk,
    input [8:0] addr,
    output reg [22:0] q
);
    reg [22:0] m[0:511];
`ifndef YOSYS
    initial $readmemb("ene.mif", m);
`endif
    always @(posedge clk) q <= m[addr];
endmodule
