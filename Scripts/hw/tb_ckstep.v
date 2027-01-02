// The counted step (#CKSTEP, #270) seen from outside: the processor of
// ckstep.cmm against logic that runs every clock, as a design on the fast clock
// has around it. Each pin has to do what it does without the step: `in` holds
// a word only in the clock its request is up, and noise in every other; every
// clock of out_en or of the stream's valid bit is one word; the stream that
// comes in brings a word every STEP clocks; the reset and the #PRACA pulse
// last one clock. The words are checked against the arithmetic done here.
// With LEAN defined it is the dedicated circuit of the same program (#266),
// which has no #PRACA and no #TOAQUI: its rounds follow one another.
`timescale 1ns / 1ps
module tb_ckstep;
    parameter int STEP = 5;
    reg clk = 0;
    always #5 clk = ~clk;
    reg rst = 0, itr = 0;
    integer errs = 0, i;

    wire [1:0] req_in, out_en;
    reg signed [31:0] in;
    wire signed [31:0] out, toma_dado;
    wire cheguei, cade_0, toma_1, toma_vld, toma_fim;
    reg taqui_0 = 0, valeu_1 = 0, vld = 0, fim = 0;
    reg signed [31:0] dado = 0;

`ifdef LEAN
    assign cheguei = 1'b0;
    ckstep_lean dut (
        .clk(clk),
        .rst(rst),
        .in_sig(in),
        .out_sig(out),
        .req_in(req_in),
        .out_en(out_en),
        .cade_0(cade_0),
        .taqui_0(taqui_0),
        .cade_dado_0(dado),
        .toma_1(toma_1),
        .valeu_1(valeu_1),
        .toma_dado(toma_dado),
        .toma_vld(toma_vld),
        .toma_fim(toma_fim),
        .cade_vld_0(vld),
        .cade_fim_0(fim)
    );
`else
    ckstep dut (
        .clk(clk),
        .rst(rst),
        .in_sig(in),
        .out_sig(out),
        .req_in(req_in),
        .out_en(out_en),
        .itr(itr),
        .cheguei(cheguei),
        .cade_0(cade_0),
        .taqui_0(taqui_0),
        .cade_dado_0(dado),
        .toma_1(toma_1),
        .valeu_1(valeu_1),
        .toma_dado(toma_dado),
        .toma_vld(toma_vld),
        .toma_fim(toma_fim),
        .cade_vld_0(vld),
        .cade_fim_0(fim)
    );
`endif

    // the input ports: port 0 gives 1, 2, 3, ...; port 1 gives 100, 200, ...
    integer n0 = 0, n1 = 0;
    reg signed [31:0] noise = 0;
    always @(posedge clk) begin
        noise <= $urandom;
        if (req_in[0]) n0 <= n0 + 1;
        if (req_in[1]) n1 <= n1 + 1;
    end
    always_comb in = req_in[0] ? n0 + 1 : req_in[1] ? 100 * (n1 + 1) : noise;

    // what each round has to send: round r reads a = 8r-7 .. 8r, b = r+1 .. r+8
    integer r_o0 = 0, r_o1 = 0, r_t = 0, chg = 0;
    reg signed [31:0] e;
    function automatic signed [31:0] cw(input integer m);  // word m of all the c blocks
        cw = (m + 1) * (m / 8 + 1 + m % 8 + 1) + (m / 8 + 1);
    endfunction
    always @(posedge clk) begin
        if (cheguei) chg <= chg + 1;
        if (out_en[0]) begin
            e = (r_o0 % 2 == 0) ? 100 * (r_o0 / 2 + 1) + r_o0 / 2 + 1 : 5000 + r_o0 / 2 + 1;
            if (out !== e) begin
                errs = errs + 1;
                $display("FAIL port 0, word %0d: %0d, not %0d", r_o0, out, e);
            end
            r_o0 = r_o0 + 1;
        end
        if (out_en[1]) begin
            if (out !== cw(r_o1)) begin
                errs = errs + 1;
                $display("FAIL port 1, word %0d: %0d, not %0d", r_o1, out, cw(r_o1));
            end
            r_o1 = r_o1 + 1;
        end
    end

    // the reader of link 1: 9 words a round, the block's last with toma_fim
    task automatic got(input logic signed [31:0] w, input logic last);
        begin
            e = (r_t % 9 == 8) ? 1000 / (r_t / 9 + 1) : cw(r_t / 9 * 8 + r_t % 9);
            if (w !== e || (r_t % 9 < 8 && last !== (r_t % 9 == 7))) begin
                errs = errs + 1;
                $display("FAIL link 1, word %0d: %0d (last %b), not %0d", r_t, w, last, e);
            end
            r_t = r_t + 1;
        end
    endtask
    always @(posedge clk) begin
        if (toma_vld) got(toma_dado, toma_fim);
        else if (toma_1 != valeu_1) begin
            got(toma_dado, toma_fim);
            valeu_1 <= toma_1;
        end
    end

    // the writer of link 0: a block of 8, the first by T and the rest a word every
    // STEP clocks with its valid bit, then one word, by T. Noise between words.
    integer round, k;
    task automatic by_t(input logic signed [31:0] w, input logic last);
        begin
            dado <= w;
            fim <= last;
            taqui_0 <= ~taqui_0;
            @(posedge clk);
            while (cade_0 != taqui_0) @(posedge clk);
        end
    endtask
    initial begin
        repeat (5) @(posedge clk);
        for (round = 1; round <= 6; round = round + 1) begin
            repeat ($urandom % 7) @(posedge clk);  // any clock of the step
            by_t(round + 1, 0);
            for (k = 1; k < 8; k = k + 1) begin
                dado <= round + 1 + k;
                vld  <= 1;
                fim  <= (k == 7);
                @(posedge clk);
                vld <= 0;
                fim <= 0;
                if (STEP > 1) dado <= $urandom;
                repeat (STEP - 1) @(posedge clk);
            end
            vld <= 0;
            repeat (STEP) @(posedge clk);
            by_t(5000 + round, 1);
        end
    end

    initial begin
        @(posedge clk);
        rst <= 1;
        @(posedge clk);
        if (STEP == 1) @(posedge clk);
        rst <= 0;
`ifdef LEAN
        wait (r_o0 == 12);
        chg = 6;
`else
        for (i = 1; i <= 6; i = i + 1) begin
            wait (chg == i);
            repeat (4 * STEP + $urandom % 7) @(posedge clk);
            if (i < 6) begin
                itr <= 1;
                @(posedge clk);
                itr <= 0;
            end
        end
`endif
        repeat (20 * STEP) @(posedge clk);
        if (chg != 6 || r_o0 != 12 || r_o1 != 48 || r_t != 54 || n0 != 48 || n1 != 6) begin
            errs = errs + 1;
            $display("FAIL: %0d rounds, %0d and %0d words out, %0d on the link, %0d and %0d read",
                     chg, r_o0, r_o1, r_t, n0, n1);
        end
        if (errs == 0) $display("ckstep %0d: ok", STEP);
        $finish;
    end
    initial begin
        #(40000 * STEP)
        $display(
            "FAIL: ckstep %0d hangs after %0d rounds, %0d %0d %0d words", STEP, chg, r_o0, r_o1, r_t
        );
        $finish;
    end
endmodule
