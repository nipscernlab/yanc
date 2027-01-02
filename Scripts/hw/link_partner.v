// The partner of one toma/cade link pair of sapho_all (link k both ways), as
// its testbench's is (Compilers/AsmComp/Sources/hdl.c): it takes each word
// toma offers a clock after it is offered, and offers one word per handshake
// to cade: FIRST, FIRST + 1, ... (N of them), then LAST. Those are the words
// of Compilers/CMMComp/Tests/sapho_all/cade_k.txt: FIRST 1 on link 0; FIRST
// 11, LAST 99 on link 1. On the processor's clock, so it serves a _sync link
// and a synchronized one. It is a circuit: LINKALL simulates with it, and
// linkall_top.v and a board need it, or sapho_all waits for ever.
module link_partner #(
    parameter int NUBITS = 32,
    parameter int FIRST  = 1,
    parameter int LAST   = 99,
    parameter int N      = 8
) (
    input                          clk,
    rst,
    input                          toma,      // from the processor
    output reg                     valeu,
    input                          cade,
    output reg                     taqui,
    output reg signed [NUBITS-1:0] cade_dado
);

    reg [$clog2(N+1)-1:0] n;  // words offered, up to N

    always @(posedge clk) begin
        if (rst) begin
            valeu     <= 1'b0;
            taqui     <= 1'b0;
            cade_dado <= 0;
            n         <= 0;
        end else begin
            valeu <= toma;
            if (taqui == cade) begin  // the last word was taken
                taqui     <= ~taqui;
                cade_dado <= (n == N) ? LAST : FIRST + n;
                if (n != N) n <= n + 1'b1;
            end
        end
    end

endmodule
