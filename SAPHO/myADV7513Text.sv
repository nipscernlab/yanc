// ----------------------------------------------------------------------------
// Text screen through an ADV7513, written by the SAPHO with toma() ----------
// ----------------------------------------------------------------------------
// The text screen of myVGAText (the same modes, RESOLUCAO and HIST_LINES, the
// same words, the same toma link, the same pins) plus the I2C writes that set
// up an ADV7513 HDMI transmitter, as on the DE10-Nano. A program that writes
// to myVGAText writes to this block unchanged: the top swaps the module and
// adds the two I2C pins (docs/design/adv7513-text.md). The block is tied to
// that chip: the writes below are its registers, and it sends DVI (picture
// only) on the HDMI connector. Another transmitter needs another block.
//
// The screen is myVGAText itself, instantiated below: one copy of the font,
// the words and the scan for both blocks.
//
// The ADV7513 is set once after reset to take 24-bit RGB 4:4:4 with separate
// syncs and send it as DVI, which is its default (ADV7513 Programming Guide,
// Rev. B, section 3 and Table 14). The eleven writes, in order:
//   0xD6 = 0xC0   HPD taken as always high: the chip powers up and keeps its
//                 registers with no monitor or with the cable pulled
//   0x41 = 0x10   power up (bit 6 = 0)
//   0x98 = 0x03, 0x9A = 0xE0, 0x9C = 0x30, 0x9D = 0x61, 0xA2 = 0xA4,
//   0xA3 = 0xA4, 0xE0 = 0xD0, 0xF9 = 0x00
//                 the fixed registers the guide says must be set after power up
//   0x16 = 0x30   8 bits a colour (its default, 00, is "invalid")
// Every other setting is the chip's default: input ID 0 (0x15), syncs passed
// through and 4:3 (0x17), no colour conversion (0x18), DVI with HDCP off
// (0xAF). Dênis's project (2026-11-05) wrote those four too, with values
// equal to the defaults except 0xAF bit 4 (HDCP frame encryption, which does
// nothing with HDCP off).
//
// The I2C is timed by the scan's lines, not by a divider: one quarter of an
// I2C bit per line (a line once hs falls, whatever the mode's polarity), so
// SCL runs at 7.9 kHz at 640x480 (31.8 us a line) to 16 kHz at 1280x1024
// (15.6 us; I2C has no lower limit), and every setup and hold time is a line
// or more. The writes start 2^WAIT_BITS lines after reset and take
// 11 x 32 x 4 lines (45 ms at 640x480). The chip needs 200 ms after its
// supply comes up; WAIT_BITS by mode (Dênis Magno, 2026-12-08, #232):
//   480: 2^13 x 31.78 us = 260 ms      600: 2^13 x 26.40 us = 216 ms
//   768: 2^14 x 20.68 us = 339 ms      960: 2^14 x 16.67 us = 273 ms
//   1024: 2^14 x 15.63 us = 256 ms
// A testbench may set WAIT_BITS lower (at least 11) to see the writes sooner.
// The ACK is not read: nothing could be done about a missing one but write
// again, and the picture shows whether the chip took the writes. SCL and SDA
// are open drain; the board pulls them up.
//
// One clock, the pixel clock of the mode, as myVGAText. The outputs are the
// ADV7513's own pins, so a board's top wires them straight to it (Dênis
// Magno, 2026-12-20: the four lines that mapped myVGAText's logic outputs
// in the top added nothing and could go wrong):
//   tx_d    D[23:0]: D[23:16] red, D[15:8] green, D[7:0] blue (input ID 0,
//           Programming Guide, Table 16), all 24 the lit pixel: white on
//           black, 0 outside the visible window
//   tx_de   DE, 1 in the visible window
//   tx_hs, tx_vs   HSYNC and VSYNC with the mode's polarity, which the chip
//           passes through (0x17 left at its default)
//   tx_clk  CLK, the pixel clock inverted: the chip latches on its rising
//           edge, and the outputs change on the rising edge of clk, so it
//           samples them half a pixel later
// The screen keeps one bit a pixel (myVGAText): colour would take another
// screen memory, not other outputs.
//
// Wiring, link k (DE10-Nano, Boards/DE10-Nano/hdmi_text/):
//   myADV7513Text hdmi (.clk(clk25), .rst(rst), .toma(toma_k), .dado(toma_dado),
//       .valeu(valeu_k), .tx_d(HDMI_TX_D), .tx_de(HDMI_TX_DE), .tx_hs(HDMI_TX_HS),
//       .tx_vs(HDMI_TX_VS), .tx_clk(HDMI_TX_CLK), .scl(I2C_SCL), .sda(I2C_SDA));
//   with the SAPHO on clk25 too: myADV7513Text #(.LINK_SYNC(1)) hdmi (...);
//   800x600 on a 40 MHz clock: myADV7513Text #(.RESOLUCAO(600)) hdmi (.clk(clk40), ...);
// Checked by Scripts/hw/tb_adv7513text.v.

module myADV7513Text #(
    parameter int NUBITS     = 32,   // width of the word toma() sends (at least 8)
    parameter int LINK_SYNC  = 0,    // 1: the SAPHO on this block's clock (toma_sync)
    parameter int RESOLUCAO  = 480,  // 480, 600, 768, 960 or 1024 (myVGAText)
    parameter int HIST_LINES = 0,    // lines kept above the screen (myVGAText)
    parameter int WAIT_BITS  = 0     // the writes start 2^WAIT_BITS lines after reset, at least
                                     // 11; 0: the mode's own (above), over 200 ms
) (
    input  logic              clk,     // the pixel clock of the mode
    input  logic              rst,
    input  logic              toma,    // from the SAPHO's toma_k: its T bit
    input  logic [NUBITS-1:0] dado,    // from the SAPHO's toma_dado
    output logic              valeu,   // to the SAPHO's valeu_k: the block's C bit
    output logic [      23:0] tx_d,    // to the ADV7513's D: 24 x the lit pixel, 0 when dark
    output logic              tx_de,   // to its DE: 1 in the visible window
    output logic              tx_hs,   // to its HSYNC: the mode's polarity
    output logic              tx_vs,   // to its VSYNC: the mode's polarity
    output logic              tx_clk,  // to its CLK: the pixel clock inverted
    inout  wire               scl,     // I2C to the ADV7513, open drain
    inout  wire               sda
);

    // the wait: the mode's own unless a testbench sets one (the table above)
    localparam int WB = (WAIT_BITS != 0) ? WAIT_BITS : (RESOLUCAO >= 768) ? 14 : 13;

    // WAIT_BITS below 11 overlaps the write counter (c[10:7] below); the
    // elaboration stops on a module named after the rule (#182)
    generate
        if (WB < 11) begin : gen_wait_check
            myADV7513Text_WAIT_BITS_must_be_at_least_11 wait_rule ();
        end
    endgenerate

    logic hs, vs, ativo, pixel;
    myVGAText #(
        .NUBITS(NUBITS),
        .LINK_SYNC(LINK_SYNC),
        .RESOLUCAO(RESOLUCAO),
        .HIST_LINES(HIST_LINES)
    ) tela (
        .clk(clk),
        .rst(rst),
        .toma(toma),
        .dado(dado),
        .valeu(valeu),
        .hs(hs),
        .vs(vs),
        .ativo(ativo),
        .pixel(pixel)
    );

    assign tx_d   = {24{pixel}};  // pixel is 0 outside the window
    assign tx_de  = ativo;
    assign tx_hs  = hs;
    assign tx_vs  = vs;
    assign tx_clk = ~clk;

    // ----------------------------------------------------------------------------
    // the ADV7513's writes: {register, value} ------------------------------------
    // ----------------------------------------------------------------------------

    localparam logic [3:0] NREGS = 4'd11;

    function automatic logic [15:0] cfg(input logic [3:0] n);
        case (n)
            4'd0:    cfg = 16'hD6_C0;
            4'd1:    cfg = 16'h41_10;
            4'd2:    cfg = 16'h98_03;
            4'd3:    cfg = 16'h9A_E0;
            4'd4:    cfg = 16'h9C_30;
            4'd5:    cfg = 16'h9D_61;
            4'd6:    cfg = 16'hA2_A4;
            4'd7:    cfg = 16'hA3_A4;
            4'd8:    cfg = 16'hE0_D0;
            4'd9:    cfg = 16'hF9_00;
            4'd10:   cfg = 16'h16_30;
            default: cfg = 16'h00_00;  // no write: NREGS stops before it
        endcase
    endfunction

    // NREGS and the end of the table agree (#182): write NREGS-1 has its own
    // line and none comes after it. The default used to stand for write 10, so
    // a write added to one and not the other repeated 0x16 without a word; now
    // the elaboration stops, on a module named after the rule. Only the end is
    // checked: a write removed in the middle still elaborates, and that line
    // falls to the default, a write of 0x00 to register 0x00.
    generate
        if (cfg(NREGS - 4'd1) == 16'h00_00 || cfg(NREGS) != 16'h00_00) begin : gen_nregs_check
            myADV7513Text_NREGS_must_match_the_cfg_table nregs_rule ();
        end
    endgenerate

    // ----------------------------------------------------------------------------
    // one counter, one step a line: the wait, then {write, slot, quarter} --------
    // ----------------------------------------------------------------------------
    // After the wait (c[WB] = 1), write n = c[10:7] takes 32 slots of four
    // quarters: slot 0 the START, 1-27 the bits of {0x72, ACK, register, ACK,
    // value, ACK}, 28 the STOP, 29-31 the bus free. The counter stops at write 11.

    logic        hs_d = 1'b1;
    logic [WB:0] c = '0;
    wire  [ 3:0] n = c[10:7];
    wire  [ 4:0] s = c[6:2];
    wire  [ 1:0] q = c[1:0];
    wire         fim = c[WB] & (n == NREGS);
    wire  [15:0] rv = cfg(n);
    wire  [26:0] bits = {8'h72, 1'b1, rv[15:8], 1'b1, rv[7:0], 1'b1};  // 1 = released

    always_ff @(posedge clk) begin
        hs_d <= hs;
        if (rst) c <= '0;
        else if (hs_d & ~hs & ~fim) c <= c + 1'b1;  // hs falls: once a line, at the start of a
                                                    // negative pulse or the end of a positive one
    end

    logic scl_r = 1'b1, sda_r = 1'b1;  // 1 = released, 0 = pulled low

    always_ff @(posedge clk)
        if (~c[WB] | fim) {scl_r, sda_r} <= 2'b11;
        else if (s == 5'd0) {scl_r, sda_r} <= {~q[1], q == 2'd0};  // START: SDA falls, SCL high
        else if (s <= 5'd27)
            {scl_r, sda_r} <= {q[1] ^ q[0], bits[5'd27-s]};  // SDA set, SCL high in q1-q2
        else if (s == 5'd28) {scl_r, sda_r} <= {q != 2'd0, q[1]};  // STOP: SDA rises, SCL high
        else {scl_r, sda_r} <= 2'b11;

    assign scl = scl_r ? 1'bz : 1'b0;
    assign sda = sda_r ? 1'bz : 1'b0;

endmodule
