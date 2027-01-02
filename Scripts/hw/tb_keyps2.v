`timescale 1ns / 1ps
// Testbench of SAPHO/myKeyPS2.sv (docs/design/ps2-keyboard.md). A keyboard
// model sends PS/2 frames with a real keyboard's timing (12.5 kHz clock,
// odd parity); a reader plays the SAPHO's side of the cade link (it takes a
// word when T != C and flips C, after a random 0-3 cycle delay, as CAD does
// when it gets there). The characters expected are written here from the
// layout tables of the design note, not from the block's table.
//
// Cases: every letter with and without Shift (both Shift keys), the digit
// row and its shifted symbols, the layout-dependent punctuation, space /
// Enter / Backspace / Tab / Esc; releases give nothing; extended keys
// (arrows, keypad Enter E0 5A and its release E0 F0 5A, a fake shift E0 12)
// give nothing and do not disturb the next key; keypad, F1, Caps Lock give
// nothing; a frame with a bad parity is dropped; a frame cut in the middle is
// forgotten after the 1 ms timeout and the next one decodes; the keyboard's
// power-on byte AA and an FA are ignored; a held key repeats; with the reader
// stalled, the queue keeps the first DEPTH characters and drops the rest.
// Added for v9.1: frames whose ps2_clk bounces at every edge (2-cycle
// glitches, below the block's filter) decode as clean ones; Ctrl+letter gives
// 1..26 with either Ctrl (left 14, right E0 14), Shift or not, and Ctrl with
// a digit or Enter gives nothing; `tem_tecla` is 1 while a character waits
// and 0 once the queue is drained; a reset of the block alone while the
// program's C is 1 hands it no phantom character, and the link works after.
// Added on 2026-12-21: Page Up (E0 7D) gives -2 and Page Down (E0 7A) -3,
// Shift held or not; keypad 9 and 3 (7D and 7A without E0) give nothing.
// Added for GitHub issue #64: with LINK_SYNC = 0 (the block's default) the
// reader runs on a clock of its own, 1.6 times the block's, and takes T
// through two flip-flops of it, as the SAPHO does; with LINK_SYNC = 1 it is
// on the block's clock. A simulation with no delays shows the function, not
// the race the synchronizer is for.
//
// Run:  iverilog -g2012 -s tb_keyps2 -Ptb_keyps2.LAYOUT=\"ABNT2\" -o k.vvp Scripts/hw/tb_keyps2.v SAPHO/myKeyPS2.sv && vvp -n k.vvp
//       (Scripts/hw/tb_keyps2.sh runs both layouts at two clocks)
module tb_keyps2;

    // verilog_lint: waive explicit-parameter-storage-type (Icarus 13 stops on == of a typed string)
    parameter LAYOUT = "US";
    parameter integer CLK_KHZ = 2000;  // small by default: the same circuit, fewer cycles
    parameter integer DEPTH = 4;  // the block's default
    parameter integer LINK_SYNC = 0;  // the block's default: the reader on another clock

    localparam bit ABNT2 = (LAYOUT == "ABNT2");

    reg clk = 0, rst = 1;
    always #(500000.0 / CLK_KHZ) clk = ~clk;

    reg ps2_clk = 1, ps2_dat = 1;
    wire taqui, tem;
    wire [31:0] dado;
    reg c = 0;

    myKeyPS2 #(
        .LAYOUT(LAYOUT),
        .NUBITS(32),
        .DEPTH(DEPTH),
        .CLK_KHZ(CLK_KHZ),
        .LINK_SYNC(LINK_SYNC)
    ) dut (
        .clk(clk),
        .rst(rst),
        .ps2_clk(ps2_clk),
        .ps2_dat(ps2_dat),
        .taqui(taqui),
        .dado(dado),
        .cade(c),
        .tem_tecla(tem)
    );

    // ---------------------------------------------------------------- keyboard --

    localparam int HALF = 40000;  // ns: half a bit at 12.5 kHz

    task automatic frame;  // one byte; bad = 1 sends a wrong parity
        input [7:0] b;
        input bad;
        reg [10:0] f;
        integer j;
        begin
            f = {1'b1, ~^b ^ bad, b, 1'b0};  // stop, odd parity, data, start
            for (j = 0; j < 11; j = j + 1) begin
                ps2_dat = f[j];
                #(HALF) ps2_clk = 0;
                #(HALF) ps2_clk = 1;
            end
            ps2_dat = 1;
            #(2 * HALF);  // gap between bytes
        end
    endtask

    localparam real GLITCH = 2.0e6 / CLK_KHZ;  // ns: 2 cycles of clk

    task automatic bouncy;  // one byte, ps2_clk bouncing at every edge
        input [7:0] b;
        reg [10:0] f;
        integer j;
        begin
            f = {1'b1, ~^b, b, 1'b0};
            for (j = 0; j < 11; j = j + 1) begin
                ps2_dat = f[j];
                #(HALF) ps2_clk = 0;
                #(GLITCH) ps2_clk = 1;
                #(GLITCH) ps2_clk = 0;  // ringing on the fall
                #(HALF - 2 * GLITCH) ps2_clk = 1;
                #(GLITCH) ps2_clk = 0;
                #(GLITCH) ps2_clk = 1;  // and on the rise
            end
            ps2_dat = 1;
            #(2 * HALF);
        end
    endtask

    task automatic cut;  // a frame that stops after 5 bits
        input [7:0] b;
        reg [10:0] f;
        integer j;
        begin
            f = {1'b1, ~^b, b, 1'b0};
            for (j = 0; j < 5; j = j + 1) begin
                ps2_dat = f[j];
                #(HALF) ps2_clk = 0;
                #(HALF) ps2_clk = 1;
            end
            ps2_dat = 1;
            #(2000000);  // 2 ms: past the 1 ms timeout
        end
    endtask

    task automatic press;
        input [7:0] sc;
        frame(sc, 0);
    endtask
    task automatic solta;
        input [7:0] sc;
        begin
            frame(8'hF0, 0);
            frame(sc, 0);
        end
    endtask
    task automatic tap;
        input [7:0] sc;
        begin
            press(sc);
            solta(sc);
        end
    endtask
    task automatic tap_ext;
        input [7:0] sc;
        begin
            frame(8'hE0, 0);
            frame(sc, 0);
            frame(8'hE0, 0);
            frame(8'hF0, 0);
            frame(sc, 0);
        end
    endtask

    // ------------------------------------------------------------ expectations --

    reg [7:0] exp[1024];
    integer nexp = 0;
    task automatic want;
        input [7:0] ch;
        begin
            exp[nexp] = ch;
            nexp = nexp + 1;
        end
    endtask

    // ------------------------------------------------- the SAPHO side (reader) --

    reg [7:0] got[1024];
    integer ngot = 0, dly = 0, errs = 0;
    reg run = 1;

    reg rclk = 0;  // the reader's own clock, 1.6 times the block's
    always #(500000.0 / CLK_KHZ / 1.6) rclk = ~rclk;
    wire rck = LINK_SYNC ? clk : rclk;
    reg ts1 = 0, ts2 = 0;  // T through two flip-flops of the reader's clock
    always @(posedge rck) begin
        ts1 <= taqui;
        ts2 <= ts1;
    end
    wire t_r = LINK_SYNC ? taqui : ts2;

    always @(posedge rck) begin
        if (!rst && run && t_r != c) begin
            if (dly == 0) begin
                // the code sign-extended: -2 is all ones but bit 0
                if (dado[31:8] !== {24{dado[7]}}) begin
                    errs = errs + 1;
                    $display("  word %h: high bits not the sign of bit 7", dado);
                end
                got[ngot] = dado[7:0];
                ngot = ngot + 1;
                c <= ~c;
                dly = $urandom % 4;
            end else dly = dly - 1;
        end
    end

    // ------------------------------------------------------------------ scancodes --

    reg [7:0] letter[26];  // a..z
    reg [7:0] digit [10];  // 1..9, 0
    initial begin
        letter[0]  = 8'h1C;
        letter[1]  = 8'h32;
        letter[2]  = 8'h21;
        letter[3]  = 8'h23;
        letter[4]  = 8'h24;
        letter[5]  = 8'h2B;
        letter[6]  = 8'h34;
        letter[7]  = 8'h33;
        letter[8]  = 8'h43;
        letter[9]  = 8'h3B;
        letter[10] = 8'h42;
        letter[11] = 8'h4B;
        letter[12] = 8'h3A;
        letter[13] = 8'h31;
        letter[14] = 8'h44;
        letter[15] = 8'h4D;
        letter[16] = 8'h15;
        letter[17] = 8'h2D;
        letter[18] = 8'h1B;
        letter[19] = 8'h2C;
        letter[20] = 8'h3C;
        letter[21] = 8'h2A;
        letter[22] = 8'h1D;
        letter[23] = 8'h22;
        letter[24] = 8'h35;
        letter[25] = 8'h1A;
        digit[0]   = 8'h16;
        digit[1]   = 8'h1E;
        digit[2]   = 8'h26;
        digit[3]   = 8'h25;
        digit[4]   = 8'h2E;
        digit[5]   = 8'h36;
        digit[6]   = 8'h3D;
        digit[7]   = 8'h3E;
        digit[8]   = 8'h46;
        digit[9]   = 8'h45;
    end

    // the shifted digit row, 1..0
    function automatic [7:0] shifted_digit;
        input integer k;
        case (k)
            0:       shifted_digit = "!";
            1:       shifted_digit = "@";
            2:       shifted_digit = "#";
            3:       shifted_digit = "$";
            4:       shifted_digit = "%";
            5:       shifted_digit = ABNT2 ? 8'd0 : "^";  // ABNT2: diaeresis
            6:       shifted_digit = "&";
            7:       shifted_digit = "*";
            8:       shifted_digit = "(";
            default: shifted_digit = ")";
        endcase
    endfunction

    // the punctuation keys: scancode, then {US, US+Shift, ABNT2, ABNT2+Shift}
    localparam int NP = 14;
    reg [ 7:0] psc[NP];
    reg [31:0] pch[NP];
    initial begin
        psc[0]  = 8'h0E;
        pch[0]  = {"`", "~", "'", "\""};
        psc[1]  = 8'h54;
        pch[1]  = {"[", "{", 8'd0, "`"};
        psc[2]  = 8'h5B;
        pch[2]  = {"]", "}", "[", "{"};
        psc[3]  = 8'h4C;
        pch[3]  = {";", ":", 8'd0, 8'd0};
        psc[4]  = 8'h52;
        pch[4]  = {"'", "\"", "~", "^"};
        psc[5]  = 8'h5D;
        pch[5]  = {"\\", "|", "]", "}"};
        psc[6]  = 8'h4A;
        pch[6]  = {"/", "?", ";", ":"};
        psc[7]  = 8'h61;
        pch[7]  = {"\\", "|", "\\", "|"};
        psc[8]  = 8'h51;
        pch[8]  = {8'd0, 8'd0, "/", "?"};
        psc[9]  = 8'h4E;
        pch[9]  = {"-", "_", "-", "_"};
        psc[10] = 8'h55;
        pch[10] = {"=", "+", "=", "+"};
        psc[11] = 8'h41;
        pch[11] = {",", "<", ",", "<"};
        psc[12] = 8'h49;
        pch[12] = {".", ">", ".", ">"};
        psc[13] = 8'h29;
        pch[13] = {" ", " ", " ", " "};
    end

    function automatic [7:0] pchar;
        input integer k;
        input sh;
        pchar = ABNT2 ? (sh ? pch[k][7:0] : pch[k][15:8]) : (sh ? pch[k][23:16] : pch[k][31:24]);
    endfunction

    // -------------------------------------------------------------------- run --

    integer k, t;
    reg [7:0] ch;

    initial begin
        #(5000000.0 / CLK_KHZ) rst = 0;

        frame(8'hAA, 0);  // the keyboard's power-on byte
        frame(8'hFA, 0);  // an acknowledge

        for (k = 0; k < 26; k = k + 1) begin
            tap(letter[k]);
            want("a" + k);
        end
        press(8'h12);  // left Shift
        for (k = 0; k < 26; k = k + 1) begin
            tap(letter[k]);
            want("A" + k);
        end
        solta(8'h12);
        press(8'h59);  // right Shift
        tap(letter[16]);
        want("Q");
        solta(8'h59);
        tap(letter[16]);
        want("q");

        for (k = 0; k < 10; k = k + 1) begin
            tap(digit[k]);
            want((k == 9) ? "0" : "1" + k);
        end
        press(8'h12);
        for (k = 0; k < 10; k = k + 1) begin
            tap(digit[k]);
            ch = shifted_digit(k);
            if (ch != 0) want(ch);
        end
        solta(8'h12);

        for (k = 0; k < NP; k = k + 1) begin
            tap(psc[k]);
            ch = pchar(k, 0);
            if (ch != 0) want(ch);
        end
        press(8'h59);
        for (k = 0; k < NP; k = k + 1) begin
            tap(psc[k]);
            ch = pchar(k, 1);
            if (ch != 0) want(ch);
        end
        solta(8'h59);

        tap(8'h5A);
        want(8'd10);  // Enter
        tap(8'h66);
        want(8'd8);  // Backspace
        tap(8'h0D);
        want(8'd9);  // Tab
        tap(8'h76);
        want(8'd27);  // Esc

        // Page Up and Page Down: -2 and -3, with Shift too; the release gives nothing
        tap_ext(8'h7D);
        want(8'hFE);
        tap_ext(8'h7A);
        want(8'hFD);
        press(8'h12);
        tap_ext(8'h7D);
        want(8'hFE);
        solta(8'h12);
        tap(8'h7D);
        tap(8'h7A);  // keypad 9 and 3, the same codes without E0: nothing
        tap(letter[0]);
        want("a");

        // keys that give nothing, and must not disturb the next one
        tap_ext(8'h75);
        tap_ext(8'h6B);  // arrows
        tap_ext(8'h5A);  // keypad Enter: E0 5A, then E0 F0 5A
        tap(8'h70);
        tap(8'h7C);
        tap(8'h79);  // keypad 0, *, +
        tap(8'h05);
        tap(8'h58);  // F1, Caps Lock
        frame(8'hE0, 0);
        frame(8'h12, 0);  // a fake shift (Print Screen sends E0 12)
        tap(letter[0]);
        want("a");  // still lower case
        frame(8'hE0, 0);
        frame(8'hF0, 0);
        frame(8'h12, 0);

        // a bad parity, then a cut frame: both lost, the next key is fine
        frame(letter[1], 1);
        tap(letter[2]);
        want("c");
        cut(letter[3]);
        tap(letter[4]);
        want("e");

        // a held key repeats
        press(letter[25]);
        press(letter[25]);
        press(letter[25]);
        solta(letter[25]);
        want("z");
        want("z");
        want("z");

        // the reader stalls: the first DEPTH characters stay, the rest are dropped
        @(posedge clk);
        run = 0;
        for (k = 0; k < DEPTH + 3; k = k + 1) begin
            tap(letter[k%26]);
            if (k < DEPTH) want("a" + (k % 26));
        end
        if (tem !== 1'b1) begin
            errs = errs + 1;
            $display("  tem_tecla %b with the queue full, want 1", tem);
        end
        @(posedge clk);
        run = 1;

        tap(letter[24]);
        want("y");  // and the queue works after it

        // ps2_clk bouncing at every edge: the filter keeps the frames whole
        bouncy(letter[7]);
        bouncy(8'hF0);
        bouncy(letter[7]);
        want("h");
        bouncy(letter[8]);
        bouncy(8'hF0);
        bouncy(letter[8]);
        want("i");

        // Ctrl: letters give 1..26, Shift or not; other keys give nothing
        press(8'h14);  // left Ctrl
        tap(letter[2]);
        want(8'd3);  // Ctrl+c
        press(8'h12);
        tap(letter[0]);
        want(8'd1);
        solta(8'h12);  // Ctrl+Shift+a
        tap(letter[7]);
        want(8'd8);  // Ctrl+h
        tap(digit[0]);  // Ctrl+1: nothing
        tap(8'h5A);  // Ctrl+Enter: nothing
        solta(8'h14);
        frame(8'hE0, 0);
        frame(8'h14, 0);  // right Ctrl
        tap(letter[25]);
        want(8'd26);  // Ctrl+z
        frame(8'hE0, 0);
        frame(8'hF0, 0);
        frame(8'h14, 0);
        tap(letter[0]);
        want("a");  // Ctrl released

        for (t = 0; t < 200000 && ngot < nexp; t = t + 1) @(posedge clk);
        repeat (100) @(posedge clk);
        if (tem !== 1'b0) begin
            errs = errs + 1;
            $display("  tem_tecla %b with the queue empty, want 0", tem);
        end

        // reset of the block alone with the program's C at 1: no phantom character
        if (c == 1'b0) begin  // bring C to 1 with one more key
            tap(letter[1]);
            want("b");
            for (t = 0; t < 200000 && ngot < nexp; t = t + 1) @(posedge clk);
            repeat (100) @(posedge clk);
        end
        @(posedge clk);
        rst <= 1;
        repeat (5) @(posedge clk);
        rst <= 0;
        repeat (2000) @(posedge clk);  // a phantom would be read here
        tap(letter[3]);
        want("d");  // and the link still works

        for (t = 0; t < 200000 && ngot < nexp; t = t + 1) @(posedge clk);
        repeat (100) @(posedge clk);

        for (k = 0; k < nexp || k < ngot; k = k + 1)
        if (k >= nexp || k >= ngot || got[k] !== exp[k]) begin
            errs = errs + 1;
            if (errs <= 5)
                $display(
                    "  char %0d: got %h, expected %h",
                    k,
                    (k < ngot) ? got[k] : 8'hxx,
                    (k < nexp) ? exp[k] : 8'hxx
                );
        end

        if (errs == 0)
            $display(
                "%0s CLK_KHZ=%0d DEPTH=%0d LINK_SYNC=%0d: ok (%0d characters)",
                LAYOUT,
                CLK_KHZ,
                DEPTH,
                LINK_SYNC,
                ngot
            );
        else
            $display(
                "%0s CLK_KHZ=%0d DEPTH=%0d LINK_SYNC=%0d: FAIL, %0d errors (%0d got, %0d expected)",
                LAYOUT,
                CLK_KHZ,
                DEPTH,
                LINK_SYNC,
                errs,
                ngot,
                nexp
            );
        $finish;
    end

endmodule
