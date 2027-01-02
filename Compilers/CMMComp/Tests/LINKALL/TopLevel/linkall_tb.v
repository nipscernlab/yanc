`timescale 1ns / 1ps
// Project pass LINKALL (Scripts/regress.sh): the whole processor (sapho_all)
// over toma/cade, and alone with its output fed back.
//   pair 1: sapho_all_a -> sapho_all_b, one clock (20 ns)
//   pair 2: sapho_all_a (20 ns) -> sapho_all_b (27.3 ns), the link synchronized,
//           the reset released in each domain through two flip-flops
//   alone : sapho_all with its input = its last output XOR 7 (starts at 7)
// A reads 7 on its port and hands its 4-bit result (model.py: 2) with toma;
// B's port carries A's last output and cade takes the same word (B checks
// that they match), so B shows model.py(2) = 0. Each port value comes from a
// register loaded on out_en, as a board would hold it for the LEDs. The A to B
// link is link 2; links 0 and 1, which sapho_all has, go to a partner of their
// own on each processor (Scripts/hw/link_partner.v).
// Outputs: output_a1/b1 (pair 1), output_a2/b2 (pair 2), output_fb (alone);
// regress checks every line against model.py.
module linkall_tb;

    reg clk_f = 0;
    always #10 clk_f = ~clk_f;  // 20 ns
    reg clk_s = 0;
    always #13.65 clk_s = ~clk_s;  // 27.3 ns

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

    // ---- pair 1, one clock
    wire signed [31:0] a1_out, a1_dado, b1_out;
    wire a1_toma, b1_cade;
    wire [1:0] a1_en, b1_en;
    wire [1:0] a1_t, a1_v, a1_c, a1_w;
    wire signed [31:0] a1_d0, a1_d1;
    wire [1:0] b1_t, b1_v, b1_c, b1_w;
    wire signed [31:0] b1_d0, b1_d1;
    reg signed [31:0] a1_q = 0, b1_q = 0;
    always @(posedge clk_f) if (a1_en[0]) a1_q <= a1_out;
    always @(posedge clk_f) if (b1_en[0]) b1_q <= b1_out;
    sapho_all_a A1 (
        .clk(clk_f),
        .rst(rst_f),
        .in_sig(32'sd7),
        .out_sig(a1_out),
        .out_en(a1_en),
        .itr(1'b0),
        .toma_0(a1_t[0]),
        .valeu_0(a1_v[0]),
        .cade_0(a1_c[0]),
        .taqui_0(a1_w[0]),
        .cade_dado_0(a1_d0),
        .toma_1(a1_t[1]),
        .valeu_1(a1_v[1]),
        .cade_1(a1_c[1]),
        .taqui_1(a1_w[1]),
        .cade_dado_1(a1_d1),
        .toma_vld(),
        .toma_fim(),
        .cade_vld_0(1'b0),
        .cade_fim_0(1'b0),
        .cade_vld_1(1'b0),
        .cade_fim_1(1'b0),
        .toma_2(a1_toma),
        .valeu_2(b1_cade),
        .toma_dado(a1_dado)
    );
    link_partner #(
        .FIRST(1)
    ) a1_l0 (
        .clk(clk_f),
        .rst(rst_f),
        .toma(a1_t[0]),
        .valeu(a1_v[0]),
        .cade(a1_c[0]),
        .taqui(a1_w[0]),
        .cade_dado(a1_d0)
    );
    link_partner #(
        .FIRST(11)
    ) a1_l1 (
        .clk(clk_f),
        .rst(rst_f),
        .toma(a1_t[1]),
        .valeu(a1_v[1]),
        .cade(a1_c[1]),
        .taqui(a1_w[1]),
        .cade_dado(a1_d1)
    );
    sapho_all_b B1 (
        .clk(clk_f),
        .rst(rst_f),
        .in_sig(a1_q),
        .out_sig(b1_out),
        .out_en(b1_en),
        .itr(1'b0),
        .toma_0(b1_t[0]),
        .valeu_0(b1_v[0]),
        .cade_0(b1_c[0]),
        .taqui_0(b1_w[0]),
        .cade_dado_0(b1_d0),
        .toma_1(b1_t[1]),
        .valeu_1(b1_v[1]),
        .cade_1(b1_c[1]),
        .taqui_1(b1_w[1]),
        .cade_dado_1(b1_d1),
        .toma_vld(),
        .toma_fim(),
        .cade_vld_0(1'b0),
        .cade_fim_0(1'b0),
        .cade_vld_1(1'b0),
        .cade_fim_1(1'b0),
        .toma_dado(),
        .cade_vld_2(1'b0),
        .cade_fim_2(1'b0),
        .cade_2(b1_cade),
        .taqui_2(a1_toma),
        .cade_dado_2(a1_dado)
    );
    link_partner #(
        .FIRST(1)
    ) b1_l0 (
        .clk(clk_f),
        .rst(rst_f),
        .toma(b1_t[0]),
        .valeu(b1_v[0]),
        .cade(b1_c[0]),
        .taqui(b1_w[0]),
        .cade_dado(b1_d0)
    );
    link_partner #(
        .FIRST(11)
    ) b1_l1 (
        .clk(clk_f),
        .rst(rst_f),
        .toma(b1_t[1]),
        .valeu(b1_v[1]),
        .cade(b1_c[1]),
        .taqui(b1_w[1]),
        .cade_dado(b1_d1)
    );

    // ---- pair 2, two clocks
    wire signed [31:0] a2_out, a2_dado, b2_out;
    wire a2_toma, b2_cade;
    wire [1:0] a2_en, b2_en;
    wire [1:0] a2_t, a2_v, a2_c, a2_w;
    wire signed [31:0] a2_d0, a2_d1;
    wire [1:0] b2_t, b2_v, b2_c, b2_w;
    wire signed [31:0] b2_d0, b2_d1;
    reg signed [31:0] a2_q = 0, b2_q = 0;
    always @(posedge clk_f) if (a2_en[0]) a2_q <= a2_out;
    always @(posedge clk_s) if (b2_en[0]) b2_q <= b2_out;
    sapho_all_a A2 (
        .clk(clk_f),
        .rst(rst_f),
        .in_sig(32'sd7),
        .out_sig(a2_out),
        .out_en(a2_en),
        .itr(1'b0),
        .toma_0(a2_t[0]),
        .valeu_0(a2_v[0]),
        .cade_0(a2_c[0]),
        .taqui_0(a2_w[0]),
        .cade_dado_0(a2_d0),
        .toma_1(a2_t[1]),
        .valeu_1(a2_v[1]),
        .cade_1(a2_c[1]),
        .taqui_1(a2_w[1]),
        .cade_dado_1(a2_d1),
        .toma_vld(),
        .toma_fim(),
        .cade_vld_0(1'b0),
        .cade_fim_0(1'b0),
        .cade_vld_1(1'b0),
        .cade_fim_1(1'b0),
        .toma_2(a2_toma),
        .valeu_2(b2_cade),
        .toma_dado(a2_dado)
    );
    link_partner #(
        .FIRST(1)
    ) a2_l0 (
        .clk(clk_f),
        .rst(rst_f),
        .toma(a2_t[0]),
        .valeu(a2_v[0]),
        .cade(a2_c[0]),
        .taqui(a2_w[0]),
        .cade_dado(a2_d0)
    );
    link_partner #(
        .FIRST(11)
    ) a2_l1 (
        .clk(clk_f),
        .rst(rst_f),
        .toma(a2_t[1]),
        .valeu(a2_v[1]),
        .cade(a2_c[1]),
        .taqui(a2_w[1]),
        .cade_dado(a2_d1)
    );
    sapho_all_b B2 (
        .clk(clk_s),
        .rst(rst_s),
        .in_sig(a2_q),
        .out_sig(b2_out),
        .out_en(b2_en),
        .itr(1'b0),
        .toma_0(b2_t[0]),
        .valeu_0(b2_v[0]),
        .cade_0(b2_c[0]),
        .taqui_0(b2_w[0]),
        .cade_dado_0(b2_d0),
        .toma_1(b2_t[1]),
        .valeu_1(b2_v[1]),
        .cade_1(b2_c[1]),
        .taqui_1(b2_w[1]),
        .cade_dado_1(b2_d1),
        .toma_vld(),
        .toma_fim(),
        .cade_vld_0(1'b0),
        .cade_fim_0(1'b0),
        .cade_vld_1(1'b0),
        .cade_fim_1(1'b0),
        .toma_dado(),
        .cade_vld_2(1'b0),
        .cade_fim_2(1'b0),
        .cade_2(b2_cade),
        .taqui_2(a2_toma),
        .cade_dado_2(a2_dado)
    );
    link_partner #(
        .FIRST(1)
    ) b2_l0 (
        .clk(clk_s),
        .rst(rst_s),
        .toma(b2_t[0]),
        .valeu(b2_v[0]),
        .cade(b2_c[0]),
        .taqui(b2_w[0]),
        .cade_dado(b2_d0)
    );
    link_partner #(
        .FIRST(11)
    ) b2_l1 (
        .clk(clk_s),
        .rst(rst_s),
        .toma(b2_t[1]),
        .valeu(b2_v[1]),
        .cade(b2_c[1]),
        .taqui(b2_w[1]),
        .cade_dado(b2_d1)
    );

    // ---- alone, output fed back
    wire signed [31:0] f_out;
    wire [1:0] f_en;
    wire [1:0] f_t, f_v, f_c, f_w;
    wire signed [31:0] f_d0, f_d1;
    reg signed [31:0] f_q = 0;
    always @(posedge clk_f) if (f_en[0]) f_q <= f_out;
    sapho_all F (
        .clk(clk_f),
        .rst(rst_f),
        .in_sig(f_q ^ 32'sd7),
        .out_sig(f_out),
        .out_en(f_en),
        .itr(1'b0),
        .toma_0(f_t[0]),
        .valeu_0(f_v[0]),
        .cade_0(f_c[0]),
        .taqui_0(f_w[0]),
        .cade_dado_0(f_d0),
        .toma_1(f_t[1]),
        .valeu_1(f_v[1]),
        .cade_1(f_c[1]),
        .taqui_1(f_w[1]),
        .cade_dado_1(f_d1),
        .toma_vld(),
        .toma_fim(),
        .cade_vld_0(1'b0),
        .cade_fim_0(1'b0),
        .cade_vld_1(1'b0),
        .cade_fim_1(1'b0),
        .toma_dado()
    );
    link_partner #(
        .FIRST(1)
    ) f_l0 (
        .clk(clk_f),
        .rst(rst_f),
        .toma(f_t[0]),
        .valeu(f_v[0]),
        .cade(f_c[0]),
        .taqui(f_w[0]),
        .cade_dado(f_d0)
    );
    link_partner #(
        .FIRST(11)
    ) f_l1 (
        .clk(clk_f),
        .rst(rst_f),
        .toma(f_t[1]),
        .valeu(f_v[1]),
        .cade(f_c[1]),
        .taqui(f_w[1]),
        .cade_dado(f_d1)
    );

    integer fa1, fb1, fa2, fb2, ffb;
    integer na1 = 0, nb1 = 0, na2 = 0, nb2 = 0, nfb = 0;
    always @(posedge clk_f)
        if (!rst_f && a1_en[0]) begin
            $fdisplay(fa1, "%0d", a1_out);
            na1 = na1 + 1;
        end
    always @(posedge clk_f)
        if (!rst_f && b1_en[0]) begin
            $fdisplay(fb1, "%0d", b1_out);
            nb1 = nb1 + 1;
        end
    always @(posedge clk_f)
        if (!rst_f && a2_en[0]) begin
            $fdisplay(fa2, "%0d", a2_out);
            na2 = na2 + 1;
        end
    always @(posedge clk_s)
        if (!rst_s && b2_en[0]) begin
            $fdisplay(fb2, "%0d", b2_out);
            nb2 = nb2 + 1;
        end
    always @(posedge clk_f)
        if (!rst_f && f_en[0]) begin
            $fdisplay(ffb, "%0d", f_out);
            nfb = nfb + 1;
        end

    task automatic close_all;
        begin
            $fclose(fa1);
            $fclose(fb1);
            $fclose(fa2);
            $fclose(fb2);
            $fclose(ffb);
        end
    endtask

    initial begin
        fa1 = $fopen("output_a1.txt", "w");
        fb1 = $fopen("output_b1.txt", "w");
        fa2 = $fopen("output_a2.txt", "w");
        fb2 = $fopen("output_b2.txt", "w");
        ffb = $fopen("output_fb.txt", "w");
        #95 rst = 0;
        wait (nb1 >= 12 && nb2 >= 12 && nfb >= 12);
        #1000;
        close_all;
        $finish;
    end

    // a stuck link ends here: the outputs are then short and the check fails
    initial begin
        #5000000;
        close_all;
        $finish;
    end

endmodule
