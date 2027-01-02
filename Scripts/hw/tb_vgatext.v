`timescale 1ns / 1ps
// Testbench of SAPHO/myVGAText.sv (docs/design/vga-text.md). It plays the
// SAPHO's side of the toma link (offers a word: flips T and waits for C), and
// checks the block from outside where it can:
//   - the picture, rebuilt from `ativo`, `pixel`, `hs` and `vs` alone, as a
//     monitor would: the timing of the mode (the totals, the pulse widths,
//     where they sit, the polarity), the glyph 'A' drawn against rows copied
//     from the font by hand, the cursor's underline on and off;
//   - the words: characters, the control codes, clear, the cursor command, a
//     scroll, ignored codes, read back from the screen memory through the
//     address of the text's top line (screen line r starts at
//     (taddr + r*COLS) mod CELLS);
//   - the handshake: a clear holds the SAPHO about CELLS cycles, a character
//     a few.
// Added for v9.1: the outputs are defined during reset (syncs 1, ativo and
// pixel 0) and never x after it; codes -126 to -1 are ignored (-126 and -125
// scroll when HIST_LINES > 0); the screen memory is never read past its end
// in the visible window; a word offered while the reset clears the
// screen is carried out after it; a reset of the block alone while T = C = 1
// takes no stale word, and the link works after.
// Added for GitHub issue #64: LINK_SYNC is the block's parameter, and with
// SKEW = 1 the word reaches the block 10 ns after T, across one of its clock
// edges, as from a SAPHO on another clock: the block as it was (T and the
// word sampled together) took the old word for the new one.
// Added for GitHub issue #232: RESOLUCAO and HIST_LINES are the block's
// parameters. At 600 the last 8 pixel lines are dark although the scan reads
// a memory line there; with HIST_LINES = H, -126 shows the H lines that left
// the top and no more, -125 comes back, and any other word brings the
// picture back to the end of the text. The read address stays inside the
// memory in the visible window.
// Run: bash Scripts/hw/tb_vgatext.sh
module tb_vgatext;

    parameter integer NUBITS     = 8;
    parameter integer LINK_SYNC  = 0;
    parameter integer SKEW       = 0;
    parameter integer RESOLUCAO  = 480;
    parameter integer HIST_LINES = 0;

    reg clk = 0, rst = 1;
    always #20 clk = ~clk;  // 25 MHz

    reg              t = 0;  // the SAPHO's T bit
    reg [NUBITS-1:0] w = 0;
    wire valeu, hs, vs, ativo, pixel;

    myVGAText #(
        .NUBITS(NUBITS),
        .LINK_SYNC(LINK_SYNC),
        .RESOLUCAO(RESOLUCAO),
        .HIST_LINES(HIST_LINES)
    ) dut (
        .clk(clk),
        .rst(rst),
        .toma(t),
        .dado(w),
        .valeu(valeu),
        .hs(hs),
        .vs(vs),
        .ativo(ativo),
        .pixel(pixel)
    );

    // the mode, from the VESA DMT table, written here apart from the block's
    localparam int HActive = RESOLUCAO == 600 ? 800
        : RESOLUCAO == 768 ? 1024
        : RESOLUCAO >= 960 ? 1280
        : 640;
    localparam int HFront = RESOLUCAO == 600 ? 40
        : RESOLUCAO == 768 ? 24
        : RESOLUCAO == 960 ? 96
        : RESOLUCAO == 1024 ? 48
        : 16;
    localparam int HSync = RESOLUCAO == 600 ? 128
        : RESOLUCAO == 768 ? 136
        : RESOLUCAO >= 960 ? 112
        : 96;
    localparam int HTotal = RESOLUCAO == 600 ? 1056
        : RESOLUCAO == 768 ? 1344
        : RESOLUCAO == 960 ? 1800
        : RESOLUCAO == 1024 ? 1688
        : 800;
    localparam int VActive = RESOLUCAO == 480 ? 480 : RESOLUCAO;
    localparam int HPol = (RESOLUCAO == 600 || RESOLUCAO >= 960) ? 1 : 0;  // 1: the pulse is high
    localparam int VPol = HPol;
    localparam int COLS = HActive / 8, ROWS = VActive / 16, CELLS = (ROWS + HIST_LINES) * COLS;
    wire    hp = (hs === HPol);  // the pulses, whatever the polarity
    wire    vp = (vs === VPol);

    integer errs = 0;
    reg     mon = 1;  // the monitor below: off for the reset cases

    // the screen memory's read address, in the visible window
    always @(posedge clk)
        if (!rst && dut.vis0 && dut.raddr >= CELLS) begin
            errs = errs + 1;
            if (errs < 12) $display("  screen memory read at %0d", dut.raddr);
        end
    // the outputs never x after reset; no pixel outside the visible window
    always @(posedge clk)
        if (!rst && ((^{hs, vs, ativo}) === 1'bx || (!ativo && pixel !== 1'b0))) begin
            errs = errs + 1;
            if (errs < 12)
                $display("  outputs hs %b vs %b ativo %b pixel %b", hs, vs, ativo, pixel);
        end

    // ------------------------------------------------------------------- toma --

    integer wait_cycles;
    task automatic toma;
        input integer v;
        begin
            @(posedge clk);
            if (SKEW) begin
                #35 t = ~t;
                #10 w = v;
            end  // T 5 ns before an edge, the word 5 ns after it
            else begin
                w = v;
                t = ~t;
            end
            wait_cycles = 0;
            while (valeu !== t) begin
                @(posedge clk);
                wait_cycles = wait_cycles + 1;
            end
            @(posedge clk);  // the write lands the cycle after C flips
        end
    endtask
    task automatic say;
        input [8*40-1:0] s;
        integer k;
        reg [7:0] ch;
        begin
            for (k = 39; k >= 0; k = k - 1) begin
                ch = s[8*k+:8];
                if (ch != 0) toma(ch);
            end
        end
    endtask

    // --------------------------------------------- the screen, through top ---

    function automatic [6:0] at;
        input integer r, c;
        integer m;
        begin
            m = dut.taddr + r * COLS;
            if (m >= CELLS) m = m - CELLS;
            at = dut.smem[m+c];
        end
    endfunction
    task automatic want_text;
        input integer r, c;
        input [8*20-1:0] s;
        input integer n;
        integer k;
        reg [7:0] e;
        begin
            for (k = 0; k < n; k = k + 1) begin
                e = s[8*(n-1-k)+:8];
                if (at(r, c + k) !== e[6:0]) begin
                    errs = errs + 1;
                    if (errs < 12)
                        $display("  screen (%0d,%0d): %0d, want '%c'", r, c + k, at(r, c + k), e);
                end
            end
        end
    endtask
    task automatic want_cursor;
        input integer r, c;
        begin
            if (dut.crow !== r || dut.ccol !== c) begin
                errs = errs + 1;
                $display("  cursor at (%0d,%0d), want (%0d,%0d)", dut.crow, dut.ccol, r, c);
            end
        end
    endtask
    task automatic want_blank_line;
        input integer r;
        integer k;
        begin
            for (k = 0; k < COLS; k = k + 1)
            if (at(r, k) !== 7'd32) begin
                errs = errs + 1;
                if (errs < 12) $display("  screen (%0d,%0d) not blank: %0d", r, k, at(r, k));
                k = COLS;
            end
        end
    endtask

    // ------------------------------------------- the picture, as a monitor ---

    reg pic[1280][1024];  // what the monitor shows
    integer x = 0, y = 0, frame_done = 0;
    reg ativo_d = 0, vp_d = 0;
    // timing as seen on the pins
    integer hcnt = 0, hlow = 0, hper = 0, h_from_vis = 0, vis_w = 0, vis_lines = 0;
    reg hp_d = 0;

    always @(posedge clk)
        if (!rst && mon) begin
            if (ativo) begin
                pic[x][y] = pixel;
                x = x + 1;
            end
            if (ativo_d && !ativo) begin
                vis_w = x;
                x = 0;
                y = y + 1;
                h_from_vis = 0;
            end else h_from_vis = h_from_vis + 1;
            if (hp && !hp_d) begin  // the hs pulse starts
                hper = hcnt;
                hcnt = 0;
                if (h_from_vis != HFront && y > 0 && y < VActive) begin
                    errs = errs + 1;
                    $display("  the hs pulse starts %0d pixels after the visible line, want %0d",
                             h_from_vis, HFront);
                end
            end else hcnt = hcnt + 1;
            if (hp) hlow = hlow + 1;
            if (!hp && hp_d && hlow != HSync) begin
                errs = errs + 1;
                $display("  hs pulse %0d, want %0d", hlow, HSync);
            end
            if (!hp && hp_d) hlow = 0;
            if (vp && !vp_d) begin
                vis_lines = y;
                y = 0;
                frame_done = frame_done + 1;
            end
            ativo_d = ativo;
            vp_d = vp;
            hp_d = hp;
        end

    // rows 0-15 of 'A' in Modern DOS 8x16, copied from the font by hand
    reg [7:0] glyph_A[16];
    initial begin
        glyph_A[0]  = 8'h00;
        glyph_A[1]  = 8'h00;
        glyph_A[2]  = 8'h38;
        glyph_A[3]  = 8'h6C;
        glyph_A[4]  = 8'hC6;
        glyph_A[5]  = 8'hC6;
        glyph_A[6]  = 8'hC6;
        glyph_A[7]  = 8'hFE;
        glyph_A[8]  = 8'hC6;
        glyph_A[9]  = 8'hC6;
        glyph_A[10] = 8'hC6;
        glyph_A[11] = 8'hC6;
        glyph_A[12] = 8'h00;
        glyph_A[13] = 8'h00;
        glyph_A[14] = 8'h00;
        glyph_A[15] = 8'h00;
    end

    task automatic check_cell_A;
        input integer r, c;
        integer i, j;
        reg [7:0] b;
        begin
            for (j = 0; j < 16; j = j + 1) begin
                for (i = 0; i < 8; i = i + 1) b[7-i] = pic[c*8+i][r*16+j];
                if (b !== glyph_A[j]) begin
                    errs = errs + 1;
                    $display("  'A' at (%0d,%0d), pixel row %0d: %h, want %h", r, c, j, b,
                             glyph_A[j]);
                end
            end
        end
    endtask
    function automatic [7:0] cell_row;
        input integer r, c, j;
        integer i;
        begin
            for (i = 0; i < 8; i = i + 1) cell_row[7-i] = pic[c*8+i][r*16+j];
        end
    endfunction

    task automatic one_frame;
        integer f;
        begin
            f = frame_done;
            while (frame_done < f + 2) @(posedge clk);
        end
    endtask

    // ------------------------------------------------------------------- run ---

    integer k;
    initial begin
        #190
        if ({hs, vs, ativo, pixel} !== {HPol == 0, VPol == 0, 2'b00}) begin
            errs = errs + 1;
            $display("  during reset: hs %b vs %b ativo %b pixel %b", hs, vs, ativo, pixel);
        end
        #10 rst = 0;
        repeat (CELLS + 100) @(posedge clk);  // reset clears the screen
        want_blank_line(0);
        want_blank_line(ROWS - 1);
        want_cursor(0, 0);

        say("Hello");
        want_text(0, 0, "Hello", 5);
        want_cursor(0, 5);
        if (wait_cycles > 4) begin
            errs = errs + 1;
            $display("  a character held the SAPHO %0d cycles", wait_cycles);
        end
        toma(10);
        say("ab");
        toma(8);
        want_text(1, 0, "a ", 2);
        want_cursor(1, 1);
        toma(9);
        want_cursor(1, 8);
        toma(-127);
        toma(5);
        toma(10);
        toma(65);
        want_text(5, 10, "A", 1);
        want_cursor(5, 11);
        toma(-127);
        toma(100);
        toma(200);
        want_cursor(0, 0);  // out of range in every mode
        toma(0);
        toma(27);
        toma(127);
        toma(200);
        want_cursor(0, 0);
        want_text(0, 0, "Hello", 5);
        for (k = -126; k < 0; k = k + 1) toma(k);  // later commands and the keyboard's special keys
        if (NUBITS > 8)
            for (k = 128; k < 256; k = k + 1)
            toma(k);  // past 8 bits, the old command codes are no command
        want_cursor(0, 0);
        want_text(0, 0, "Hello", 5);
        toma(-127);
        toma(1);
        toma(COLS - 2);
        toma(8'h58);
        toma(8'h59);  // 'X' and 'Y' in the last two columns: past them, the next line
        want_text(1, COLS - 2, "XY", 2);
        want_cursor(2, 0);
        toma(-127);
        toma(3);
        toma(COLS - 5);
        toma(9);
        want_cursor(4, 0);  // tab past the last stop: next line

        // the picture: 'A' at (5,10), the cursor's underline blinking at (5,11)
        toma(-127);
        toma(5);
        toma(11);
        force dut.frames = 5'h10;
        one_frame;
        check_cell_A(5, 10);
        if (cell_row(5, 11, 14) !== 8'hFF || cell_row(5, 11, 15) !== 8'hFF) begin
            errs = errs + 1;
            $display("  the cursor's underline is not lit");
        end
        force dut.frames = 5'h00;
        one_frame;
        if (cell_row(5, 11, 14) !== 8'h00) begin
            errs = errs + 1;
            $display("  the cursor's underline does not blink off");
        end
        release dut.frames;
        if (vis_w !== HActive) begin
            errs = errs + 1;
            $display("  a visible line has %0d pixels, want %0d", vis_w, HActive);
        end
        if (vis_lines !== VActive) begin
            errs = errs + 1;
            $display("  a frame has %0d visible lines, want %0d", vis_lines, VActive);
        end
        if (hper !== HTotal - 1) begin
            errs = errs + 1;
            $display("  hs period %0d, want %0d", hper + 1, HTotal);
        end
        // the pixel lines below the last text line (600: 592 to 599) stay dark, though
        // the scan reads a memory line there ("Hello" is on the line it reads at 600)
        for (y = ROWS * 16; y < VActive; y = y + 1)
        for (x = 0; x < HActive; x = x + 1)
        if (pic[x][y] !== 1'b0) begin
            errs = errs + 1;
            if (errs < 12) $display("  pixel (%0d,%0d) below the text is lit", x, y);
            x = HActive;
            y = VActive;
        end
        x = 0;
        y = 0;

        // scroll: a new line from the last screen line
        toma(-127);
        toma(ROWS - 1);
        toma(0);
        say("last");
        toma(-127);
        toma(0);
        toma(0);
        say("first");
        toma(-127);
        toma(ROWS - 1);
        toma(4);
        toma(10);
        if (dut.taddr !== COLS) begin
            errs = errs + 1;
            $display("  the top line at address %0d after a scroll, want %0d", dut.taddr, COLS);
        end
        want_text(ROWS - 2, 0, "last", 4);
        want_blank_line(ROWS - 1);
        want_cursor(ROWS - 1, 0);
        if (wait_cycles < COLS) begin
            errs = errs + 1;
            $display("  a scroll held the SAPHO %0d cycles, want at least %0d", wait_cycles, COLS);
        end
        say("new");
        want_text(ROWS - 1, 0, "new", 3);

        // clear
        toma(-128);
        if (wait_cycles < CELLS) begin
            errs = errs + 1;
            $display("  a clear held the SAPHO %0d cycles, want at least %0d", wait_cycles, CELLS);
        end
        want_blank_line(0);
        want_blank_line(ROWS - 2);
        want_blank_line(ROWS - 1);
        want_cursor(0, 0);
        if (dut.taddr !== 0) begin
            errs = errs + 1;
            $display("  the top line at address %0d after a clear, want 0", dut.taddr);
        end

        // the history: ROWS + H lines written, line 1 an 'A' and the others a '.',
        // so the ring keeps lines 1 to ROWS + H and line 0 is gone; H lines back the
        // picture's top line is line 1, and one more changes nothing
        if (HIST_LINES > 0) begin
            for (k = 0; k < ROWS + HIST_LINES; k = k + 1) begin
                toma(k == 1 ? "A" : ".");
                toma(10);
            end
            for (k = 0; k < HIST_LINES; k = k + 1) toma(-126);
            one_frame;
            check_cell_A(0, 0);
            toma(-126);
            one_frame;
            check_cell_A(0, 0);
            if (dut.back !== HIST_LINES) begin
                errs = errs + 1;
                $display("  scrolled back %0d lines, want %0d", dut.back, HIST_LINES);
            end
            toma(-125);
            one_frame;
            if (cell_row(0, 0, 4) === glyph_A[4]) begin
                errs = errs + 1;
                $display("  -125 left line 1 at the top");
            end
            toma("Q");
            if (dut.back !== 0 || dut.vaddr !== dut.taddr) begin
                errs = errs + 1;
                $display("  a character left the picture scrolled back (%0d lines)", dut.back);
            end
            want_text(ROWS - 1, 0, "Q", 1);
            toma(-128);
        end

        // the SAPHO and the block reset together (T back to 0); a word offered at
        // once waits for the screen to be cleared and is carried out
        mon = 0;
        @(posedge clk);
        rst <= 1;
        t = 0;
        repeat (5) @(posedge clk);
        rst <= 0;
        toma("Q");
        if (wait_cycles < CELLS) begin
            errs = errs + 1;
            $display("  a word right after reset waited %0d cycles, want at least %0d",
                     wait_cycles, CELLS);
        end
        want_text(0, 0, "Q", 1);
        want_cursor(0, 1);

        // the block alone resets while T = C = 1: no stale word is taken
        if (t == 1'b0) toma("R");
        @(posedge clk);
        rst <= 1;
        repeat (5) @(posedge clk);
        rst <= 0;
        repeat (CELLS + 100) @(posedge clk);
        if (valeu !== t) begin
            errs = errs + 1;
            $display("  after a reset of the block alone C = %b, T = %b", valeu, t);
        end
        want_blank_line(0);
        want_cursor(0, 0);
        toma("Z");
        want_text(0, 0, "Z", 1);

        if (errs == 0)
            $display(
                "RESOLUCAO=%0d HIST_LINES=%0d NUBITS=%0d LINK_SYNC=%0d SKEW=%0d: ok",
                RESOLUCAO,
                HIST_LINES,
                NUBITS,
                LINK_SYNC,
                SKEW
            );
        else
            $display(
                "RESOLUCAO=%0d HIST_LINES=%0d NUBITS=%0d LINK_SYNC=%0d SKEW=%0d: FAIL, %0d errors",
                RESOLUCAO,
                HIST_LINES,
                NUBITS,
                LINK_SYNC,
                SKEW,
                errs
            );
        $finish;
    end

endmodule
