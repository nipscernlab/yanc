// sv1.sv for 3000 clocks: y after each, one line a clock, for vhdl_all.sh
module sv1_tb;
    reg clk = 0;
    wire [31:0] y;
    integer i;
    sv1 u (
        .clk(clk),
        .y  (y)
    );
    initial begin
        #1;
        for (i = 0; i < 3000; i = i + 1) begin
            #5 clk = 1;
            #1 $display("%b", y);
            #4 clk = 0;
        end
        $finish;
    end
endmodule
