// Two SAPHOs on two clocks, joined by one synchronized toma/cade link: the
// LINKALL pair (docs/design/toma-and-cade.md 8.6) as a board would hold it, the top
// timed by fmax_link.sh (Quartus) and vfmax_link.sh (Vivado). clk_a and clk_b
// from two pins, the reset released in each domain through two flip-flops,
// A's input from four switches, B's input port fed by A's last output (a
// register on clk_a, as linkall_tb.v does), B's last output on four LEDs. The
// pair's link is link 2; links 0 and 1 of each go to a partner beside it
// (link_partner.v), which adds a few dozen registers.
module linkall_top (
    input        clk_a,
    clk_b,
    rst,
    input  [3:0] sw,
    output [3:0] led
);

    reg ra1 = 1, ra2 = 1, rb1 = 1, rb2 = 1;
    always @(posedge clk_a) begin
        ra1 <= rst;
        ra2 <= ra1;
    end
    always @(posedge clk_b) begin
        rb1 <= rst;
        rb2 <= rb1;
    end

    wire signed [31:0] a_out, a_dado, b_out;
    wire a_toma, b_cade;
    wire [1:0] a_en, b_en;
    wire [1:0] a_t, a_v, a_c, a_w;
    wire signed [31:0] a_d0, a_d1;
    wire [1:0] b_t, b_v, b_c, b_w;
    wire signed [31:0] b_d0, b_d1;
    reg signed [31:0] a_q = 0;
    reg        [ 3:0] b_q = 0;
    always @(posedge clk_a) if (a_en[0]) a_q <= a_out;
    always @(posedge clk_b) if (b_en[0]) b_q <= b_out[3:0];

    sapho_all_a A (
        .clk(clk_a),
        .rst(ra2),
        .in_sig({28'd0, sw}),
        .out_sig(a_out),
        .req_in(),
        .out_en(a_en),
        .itr(1'b0),
        .cheguei(),
        .toma_0(a_t[0]),
        .valeu_0(a_v[0]),
        .cade_0(a_c[0]),
        .taqui_0(a_w[0]),
        .cade_dado_0(a_d0),
        .toma_1(a_t[1]),
        .valeu_1(a_v[1]),
        .cade_1(a_c[1]),
        .taqui_1(a_w[1]),
        .cade_dado_1(a_d1),
        .toma_vld(),
        .toma_fim(),
        .cade_vld_0(1'b0),
        .cade_fim_0(1'b0),
        .cade_vld_1(1'b0),
        .cade_fim_1(1'b0),
        .toma_2(a_toma),
        .valeu_2(b_cade),
        .toma_dado(a_dado)
    );
    link_partner #(
        .FIRST(1)
    ) a_l0 (
        .clk(clk_a),
        .rst(ra2),
        .toma(a_t[0]),
        .valeu(a_v[0]),
        .cade(a_c[0]),
        .taqui(a_w[0]),
        .cade_dado(a_d0)
    );
    link_partner #(
        .FIRST(11)
    ) a_l1 (
        .clk(clk_a),
        .rst(ra2),
        .toma(a_t[1]),
        .valeu(a_v[1]),
        .cade(a_c[1]),
        .taqui(a_w[1]),
        .cade_dado(a_d1)
    );
    sapho_all_b B (
        .clk(clk_b),
        .rst(rb2),
        .in_sig(a_q),
        .out_sig(b_out),
        .req_in(),
        .out_en(b_en),
        .itr(1'b0),
        .cheguei(),
        .toma_0(b_t[0]),
        .valeu_0(b_v[0]),
        .cade_0(b_c[0]),
        .taqui_0(b_w[0]),
        .cade_dado_0(b_d0),
        .toma_1(b_t[1]),
        .valeu_1(b_v[1]),
        .cade_1(b_c[1]),
        .taqui_1(b_w[1]),
        .cade_dado_1(b_d1),
        .toma_vld(),
        .toma_fim(),
        .cade_vld_0(1'b0),
        .cade_fim_0(1'b0),
        .cade_vld_1(1'b0),
        .cade_fim_1(1'b0),
        .toma_dado(),
        .cade_vld_2(1'b0),
        .cade_fim_2(1'b0),
        .cade_2(b_cade),
        .taqui_2(a_toma),
        .cade_dado_2(a_dado)
    );
    link_partner #(
        .FIRST(1)
    ) b_l0 (
        .clk(clk_b),
        .rst(rb2),
        .toma(b_t[0]),
        .valeu(b_v[0]),
        .cade(b_c[0]),
        .taqui(b_w[0]),
        .cade_dado(b_d0)
    );
    link_partner #(
        .FIRST(11)
    ) b_l1 (
        .clk(clk_b),
        .rst(rb2),
        .toma(b_t[1]),
        .valeu(b_v[1]),
        .cade(b_c[1]),
        .taqui(b_w[1]),
        .cade_dado(b_d1)
    );

    assign led = b_q;

endmodule
