`timescale 1ns / 1ps
// Project pass LINKB (Scripts/regress.sh): the link bursts, toma(k, a) and
// cade(k, a) (#262, docs/design/burst.md section 11).
//   lkb_w  (20 ns) writes on link 0 to lkb_rs (20 ns, the _sync forms: the
//          words after the first a word a clock, with toma_vld) and on link 1
//          to lkb_ra (27.3 ns, synchronized: a word per handshake)
//   lkb_rs puts what it took on output_sync.txt, lkb_ra on output_async.txt
// Wiring of writer W's link i to reader R's link j, as for toma/cade, plus
// the burst's two bits, one for every link of the writer:
//   W.toma_vld -> R.cade_vld_j,  W.toma_fim -> R.cade_fim_j
// regress checks each output against the sequence the programs say.
module linkb_tb;

    reg clk_f = 0;
    always #10 clk_f = ~clk_f;  // 20 ns
    reg clk_s = 0;
    always #13.65 clk_s = ~clk_s;  // 27.3 ns

    // one reset source, released in each domain through two flip-flops
    reg rst = 1;
    reg rf1 = 1, rf2 = 1, rs1 = 1, rs2 = 1;
    always @(posedge clk_f) begin
        rf1 <= rst;
        rf2 <= rf1;
    end
    always @(posedge clk_s) begin
        rs1 <= rst;
        rs2 <= rs1;
    end
    wire rst_f = rf2, rst_s = rs2;

    wire [31:0] w_dado, w_out, s_out, a_out;
    wire w_t0, w_t1, w_vld, w_fim, s_c0, a_c0;
    wire [0:0] w_en, s_en, a_en;

    lkb_w W (
        .clk(clk_f),
        .rst(rst_f),
        .out_sig(w_out),
        .out_en(w_en),
        .toma_0(w_t0),
        .valeu_0(s_c0),
        .toma_1(w_t1),
        .valeu_1(a_c0),
        .toma_dado(w_dado),
        .toma_vld(w_vld),
        .toma_fim(w_fim)
    );
    lkb_rs S (
        .clk(clk_f),
        .rst(rst_f),
        .out_sig(s_out),
        .out_en(s_en),
        .cade_0(s_c0),
        .taqui_0(w_t0),
        .cade_dado_0(w_dado),
        .cade_vld_0(w_vld),
        .cade_fim_0(w_fim)
    );
    lkb_ra A (
        .clk(clk_s),
        .rst(rst_s),
        .out_sig(a_out),
        .out_en(a_en),
        .cade_0(a_c0),
        .taqui_0(w_t1),
        .cade_dado_0(w_dado),
        .cade_vld_0(w_vld),
        .cade_fim_0(w_fim)
    );

    integer fs, fa;
    integer ns = 0, na = 0, done = 0;
    always @(posedge clk_f)
        if (!rst_f && s_en[0]) begin
            $fdisplay(fs, "%0d", s_out);
            ns = ns + 1;
        end
    always @(posedge clk_s)
        if (!rst_s && a_en[0]) begin
            $fdisplay(fa, "%0d", a_out);
            na = na + 1;
        end
    always @(posedge clk_f) if (!rst_f && w_en[0]) done = 1;

    task automatic close_all;
        begin
            $fclose(fs);
            $fclose(fa);
        end
    endtask

    initial begin
        fs = $fopen("output_sync.txt", "w");
        fa = $fopen("output_async.txt", "w");
        #95 rst = 0;
        wait (done == 1 && ns == 24 && na == 26);
        #1000;
        close_all;
        $finish;
    end

    // a link that never closes ends here: the outputs are then short
    initial begin
        #2000000;
        close_all;
        $finish;
    end

endmodule
