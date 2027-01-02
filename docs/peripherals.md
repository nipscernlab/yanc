# Peripherals

Blocks in the `SAPHO/` folder that sit beside a processor, in the Verilog
top level you write: they are not generated from a program, you instantiate
them and wire them to the processor's pins. Each one has a testbench under
`Scripts/hw/` that the regress runs.

| block | what it is | the program reads or writes it with |
|---|---|---|
| `myFIFO` | a buffer of words, one clock | `out()` on one side, `in()` on the other |
| `myDCFIFO` | a buffer of words between two clocks | `out()` on one side, `in()` on the other |
| `myKeyPS2` | a PS/2 keyboard, characters ready | `cade_sync(k)` |
| `myVGAText` | a VGA text screen, 80 x 30 to 160 x 64 characters, with an optional history | `toma_sync(k, w)` |
| `myADV7513Text` | the same text screen through an ADV7513 HDMI transmitter (DVI) | `toma_sync(k, w)` |

## FIFOs: `myFIFO` and `myDCFIFO`

When a program produces a buffer of words for another (or for other logic),
a FIFO between an output port and an input port lets the writer go on
without waiting for each word to be taken.

- `myFIFO`: one clock. Ports `clk`, `sclr`, `data`, `wrreq`, `full`, `q`,
  `rdreq`, `empty`, `almost_empty`, `usedw`; parameters `WORD`, `LENGTH`,
  `ALMOST`. It holds `LENGTH - 1` words; `LENGTH` is a power of two, at
  least 2.
- `myDCFIFO`: two clocks, ports in the style of the Quartus `dcfifo`:
  `aclr`; `wrclk`, `data`, `wrreq`, `wrfull`, `wrusedw` on the writer's
  side; `rdclk`, `rdreq`, `q`, `rdempty`, `rdalmost_empty`, `rdusedw` on the
  reader's. It holds `LENGTH` words (a power of two, at least 4); a word shows up on the
  reader's side 2 to 3 reader cycles after it is written. Hold `aclr` for a
  few cycles of the slower clock.

A `LENGTH` outside those rules stops the elaboration, with the rule in the
message (in Yosys, `synth` and `hierarchy -check` stop; `hierarchy` alone
takes the missing module as an empty box and goes on) (`myFIFO_LENGTH_must_be_a_power_of_two_at_least_2`):
the pointers wrap only at a power of two, and a `myFIFO` of 100 accepted
127 words and 27 of them read back wrong, without a sign.

In both, the word on `data` is stored in the cycle `wrreq` is 1, `q` shows
the oldest word, and `rdreq` moves to the next. Wired to two SAPHOs (as the
regress does in `Compilers/CMMComp/Tests/FIFO`):

```verilog
// writer: out() on port 0
fifo_w W (.clk(clk_a), .rst(rst_a), .out_sig(w_out), .out_en(w_en));
myDCFIFO #(.WORD(16), .LENGTH(16)) D (.aclr(rst),
    .wrclk(clk_a), .data(w_out), .wrreq(w_en[0]), .wrfull(full),
    .rdclk(clk_b), .rdreq(r_req[0]), .rdempty(empty), .q(q));
// reader: in(1) is the empty flag, in(0) takes the oldest word
assign r_in = r_req[1] ? {15'd0, empty} : q;
fifo_r R (.clk(clk_b), .rst(rst_b), .in_sig(r_in), .req_in(r_req), .out_sig(r_out), .out_en(r_en));
```

The reader waits with `while (in(1)) { }` and takes a word with
`x = in(0);`. A writer that may outrun the reader reads the full flag the
same way before each `out()`.

Checked by `Scripts/hw/tb_fifo.v` and `Scripts/hw/tb_dcfifo.v`.

## Character codes: keyboard and screen

The keyboard and the screen share one table of codes, so a program can
pass what `cade_sync()` returns straight to `toma_sync()`. A code is an
int of 8 bits, from -128 to 127, so a program writes the same numbers at
any `#NUBITS`:

| codes | what they are | keyboard | screen |
|---|---|---|---|
| 0 to 127 | ASCII | gives them | draws 32 to 126, obeys 8, 9, 10, ignores the rest |
| -128 to -97 | screen commands | never gives them | -128 clear, -127 cursor, -126 and -125 the history; -124 to -97 kept for later commands, ignored now |
| -96 to -1 | the keyboard's special keys | -2 Page Up, -3 Page Down; the rest kept (arrows, F-keys... later) | always ignored |

A code the screen ignores costs the program one `toma` and nothing else,
so an echo loop `toma_sync(1, cade_sync(0));` stays correct when the
keyboard learns new keys. To page through the screen's history with Page
Up and Page Down, a program writes -126 for -2 and -125 for -3; the C++
`<iostream>` does it while it reads a line
([C++](language-cpp.md#text-on-the-keyboard-and-the-screen)):

```c
int c = cade_sync(0);
if (c == -2) c = -126; else if (c == -3) c = -125;
toma_sync(1, c);
```

## Keyboard: `myKeyPS2`

A PS/2 keyboard read with `cade()`: the block takes the keyboard's two
wires and hands the program one character per key press, ready to use.

```c
int c = cade_sync(0);     // waits for a key; c is its character
```

**What the program gets.** Only presses (holding a key repeats it, the
keyboard's own repeat). Every word is a character: the printable ASCII of
the key's position on the chosen layout, Shift included, or Enter = 10,
Backspace = 8, Tab = 9, Esc = 27, and Page Up = -2 and Page Down = -3,
Shift or Ctrl held or not (2026-12-21). Other keys without an ASCII
character give nothing: the arrows, F1 to F12, the numeric keypad, Caps Lock (only Shift
makes capitals), and on ABNT2 the `ç`, the acute `´` and the diaeresis
`¨`. ABNT2's accent keys give the accent itself (`~`, `^`, `` ` ``), with
no composition.

**Ctrl.** With either Ctrl held, a letter gives its control code, as on a
terminal: Ctrl+A = 1 up to Ctrl+Z = 26, with or without Shift (so Ctrl+H,
Ctrl+I and Ctrl+J are 8, 9 and 10, the same as Backspace, Tab and Enter).
Ctrl with any other key gives nothing.

**Parameters.**

| parameter | default | meaning |
|---|---|---|
| `LAYOUT` | `"ABNT2"` | `"ABNT2"` or `"US"`: which symbol each key position gives |
| `NUBITS` | 32 | width of the word `cade()` returns (the program's `#NUBITS`, at least 8) |
| `DEPTH` | 4 | characters the block holds while the program does not read; one more is dropped |
| `CLK_KHZ` | 25000 | the clock in kHz, to count a 1 ms timeout and to size the `ps2_clk` filter, about 320 ns (a wrong value just changes them) |
| `LINK_SYNC` | 0 | 0: the program's `cade_k` goes through two flip-flops of the block's clock, so the processor may be on any clock; 1: the processor on the block's clock, two cycles less a key |

**Pins.**

| pin | direction | connect to |
|---|---|---|
| `clk`, `rst` | in | the processor's clock and reset |
| `ps2_clk`, `ps2_dat` | in | the keyboard (inputs only: nothing is sent to the keyboard) |
| `taqui` | out | the processor's `taqui_k` |
| `dado` | out | the processor's `cade_dado_k` |
| `cade` | in | the processor's `cade_k` |
| `tem_tecla` | out | optional: 1 while a character waits; to an input port |

**Wiring**, link 0, on the processor's clock:

```verilog
nucleo sapho (.clk(clk), .rst(rst), .in_sig(in_sig), .out_sig(out_sig), .req_in(req_in), .out_en(out_en),
              .cade_0(cade_0), .taqui_0(taqui_0), .cade_dado_0(cade_dado_0));

myKeyPS2 #(.LAYOUT("ABNT2"), .CLK_KHZ(25000), .LINK_SYNC(1)) kbd (
    .clk(clk), .rst(rst), .ps2_clk(PS2_CLK), .ps2_dat(PS2_DAT),
    .taqui(taqui_0), .dado(cade_dado_0), .cade(cade_0));
```

The same in C± and in C++: `c = cade_sync(0);`. With the block on another
clock than the processor, the program uses the plain `cade(0)` instead,
whose link synchronizes the block's bit on the processor's side
([Several processors](multiprocessor.md)), and the block is left at
`LINK_SYNC` 0, which synchronizes the program's bit on its side. Up to
v9.1 the block had no such parameter and took the program's bit as it came,
right only on one clock (GitHub issue #64).

**Is there a key?** `cade_sync(0)` waits until a key comes. A program that
has other work to do wires `tem_tecla` to an input port and reads it first:

```verilog
assign in_sig = tem;                 // port 0: 1 while a character waits
```

```c
if (in(0)) c = cade_sync(0);         // takes a key only when there is one
```

**Reset.** On reset the block's T bit takes the program's C bit, so the
block can be reset alone, with the processor running, without handing the
program a character nobody typed. The queue is emptied.

**Clock.** The link is a handshake, not a timing, so the processor's clock
does not have to be any particular one: the testbench runs the block at 2
and at 25 MHz. The block samples the keyboard's 10 to 17 kHz clock, so keep
the processor well above that (a few MHz). `ps2_clk` is filtered: a new
level counts only after it holds for about 320 ns of `clk` (8 cycles up to
25 MHz, 32 at 100 MHz, never fewer than 8), so a slow or ringing edge on the
open-drain line does not count twice. `CLK_KHZ` sizes that filter and the
1 ms after which a frame cut in the middle (noise, a keyboard plugged in
with the board on) is forgotten.

**Size**, measured with Quartus 24.1 on a Cyclone IV E (DE2-115), `DEPTH` 4,
before `LINK_SYNC` and before #182 resized the filter (the block as it is
now is not measured):
294 logic elements and 99 registers, no memory bits. The queue stays in
flip-flops: the read is registered, so a synthesizer may use a memory
block, but Quartus keeps memories this small in logic.

**An 8-bit processor is enough**: a character fits in 8 bits. The regress
runs the block on two SAPHOs with `#NUBITS 8` (`Compilers/CMMComp/Tests/KEYPS2`):
a C± one on a US keyboard and a C++ one on an ABNT2 keyboard, both echoing
`cade_sync(0)` to a port. In C++ the word width is `#pragma yanc nubits 8`.
With the screen block, a whole keyboard-and-screen system fits in an 8-bit
SAPHO too (regress pass `VGATEXT`).

Checked by `Scripts/hw/tb_keyps2.v`: every key of both layouts with and
without Shift, releases, extended keys, a bad parity, a cut frame, a full
queue, frames whose `ps2_clk` rings at every edge, Ctrl with both Ctrl keys,
`tem_tecla`, a reset of the block alone. Design and decisions: [design/ps2-keyboard.md](design/ps2-keyboard.md).

## Screen: `myVGAText`

A VGA text screen written with `toma()`: characters of 8 x 16 pixels, white
on black, with a blinking underline cursor, at the resolution chosen by the
parameter `RESOLUCAO` (640 x 480, 80 columns by 30 lines, unless it says
otherwise). The program sends one word at a time, and the block shows it.

```c
toma_sync(1, 'A');        // writes A at the cursor
toma_sync(1, -128);       // clears the screen (the program waits until it is done)
```

**The words.**

| words | effect |
|---|---|
| 32 to 126 | the character, at the cursor; the cursor advances (past the last column, the next line) |
| 10 | column 0 of the next line |
| 8 | the cursor back one column, a space written there; nothing at column 0 |
| 9 | the next column that is a multiple of 8 |
| -128 | clear: the whole screen blank, the cursor at line 0, column 0 |
| -127, line, column | three words: the cursor at that line and column (out of range gives 0) |
| -126 | the picture one line back into the history (with `HIST_LINES` above 0; ignored otherwise) |
| -125 | the picture one line forward, up to the end of the text |
| anything else | ignored: -124 to -97 are kept for later commands, -96 to -1 are the keyboard's special keys ([codes](#character-codes-keyboard-and-screen)) |

A new line from the last line **scrolls** the screen up: the text moves one
line up and the last line comes out blank. The block takes a word only when
it can carry it out, and answers the `toma` only when it is done: one cycle
for a character, one line of columns for a scroll (80 at 640 x 480), the
whole memory for a clear (2,400 cycles at 640 x 480 without history), one
a line for the line of -127. The program never
waits on a port of its own, and no character is lost while the screen
clears.

**The history.** With `HIST_LINES` = H, the block keeps the H lines that
left the top of the screen. -126 shows the picture one line further back,
up to H lines; -125 one line forward, up to the end of the text. Any other
word, a character above all, brings the picture back to the end of the
text, as a terminal does, and is carried out there. The cursor shows where
its line is in the picture, and is out of sight when the picture is far
enough back. The keyboard sends -2 and -3 for Page Up and Page Down, and a
program that wants them to move the picture writes -126 and -125 for them, as
`std::cin` and `getchar` do.

```c
toma_sync(1, -126);       // one line back
toma_sync(1, -125);       // one line forward
```

A helper in C++, as the regress program `Tests/VGATEXT/vga_cpp.cpp` does:

```cpp
void escreve(const char *s) { while (*s) toma_sync(1, *s++); }
void cursor(int linha, int coluna) { toma_sync(1, -127); toma_sync(1, linha); toma_sync(1, coluna); }
```

**Parameters.** `NUBITS` (32): the width of the word `toma()` sends, the
program's `#NUBITS`; at least 8 (the commands fit in 8 bits). `LINK_SYNC`
(0): 0 puts the program's `toma_k` through two flip-flops of the pixel
clock, so the processor may be on any clock; 1, the processor on the pixel
clock, saves two cycles a word. `RESOLUCAO` (480): the mode, from the
table below; the block builds only the circuit of that mode, and it cannot
change while the system runs. `HIST_LINES` (0): the lines of history; each
costs one line of the screen memory (7 bits a column) and makes a clear
that much longer.

| `RESOLUCAO` | picture (VESA, 60 Hz) | pixel clock | text | syncs | screen memory |
|---|---|---|---|---|---|
| 480 | 640 x 480 | 25.175 MHz | 80 x 30 | negative | 2,400 x 7 bits |
| 600 | 800 x 600 | 40 MHz | 100 x 37 | positive | 3,700 x 7 bits |
| 768 | 1024 x 768 | 65 MHz | 128 x 48 | negative | 6,144 x 7 bits |
| 960 | 1280 x 960 | 108 MHz | 160 x 60 | positive | 9,600 x 7 bits |
| 1024 | 1280 x 1024 | 108 MHz | 160 x 64 | positive | 10,240 x 7 bits |

At 800 x 600 the 600 lines hold 37 lines of text and 8 pixel lines more,
which stay dark. The memory column is without history; with it, add
`HIST_LINES` x the columns. Dênis Magno wrote the modes and the history
(2026-12-08, GitHub issue #232) and, by his account, ran them on the
DE2-115 (VGA) and the DE10-Nano (HDMI) from 640 x 480 to 1280 x 960; this block, which takes his
modes into the yanc, has been simulated in every mode but not yet run on a
board.

**Pins.**

| pin | direction | connect to |
|---|---|---|
| `clk`, `rst` | in | the pixel clock of the mode, reset (active high; reset also clears the screen; the syncs stay inactive and the screen dark while it is held) |
| `toma` | in | the processor's `toma_k` |
| `dado` | in | the processor's `toma_dado` |
| `valeu` | out | the processor's `valeu_k` |
| `hs`, `vs` | out | the sync pulses, with the mode's polarity (the table above) |
| `ativo` | out | 1 in the visible window |
| `pixel` | out | 1 = lit, 0 outside the window |

**The board.** The outputs are logic, the same on every board; the top of
each board maps them to its converter. The DE2-115 (8 bits a colour, an
ADV7123 converter):

```verilog
assign VGA_R = {8{pixel & ativo}};
assign VGA_G = {8{pixel & ativo}};
assign VGA_B = {8{pixel & ativo}};
assign VGA_BLANK_N = ativo;
assign VGA_SYNC_N  = 1'b0;
assign VGA_CLK     = ~clk;           // the pixel clock, inverted
assign VGA_HS = hs;
assign VGA_VS = vs;
```

The converter latches the colour on the rising edge of `VGA_CLK`. The
block's outputs change on the rising edge of `clk`, so with `VGA_CLK = clk`
the converter samples them as they change, with only the routing delays as
margin; inverted, it samples them half a period (20 ns at 25 MHz) later, in
the middle of the pixel. **Checked on the board** (DE2-115, Dênis, 2026-10): the
project sent to him on 2026-10-20, with `VGA_CLK = ~clk` as above, shows
the picture. His earlier project, with the clock not inverted, did too, so
on this board both work; the inverted clock is the one with the margin.

A board with a resistor converter (4 bits a colour, say) takes `{4{pixel &
ativo}}` on each colour and only the sync pins.

**Clock.** The block's clock is the pixel clock of its mode, from a PLL on
the board. A processor on that same clock writes with `toma_sync(k, w)`, and
the block may take `.LINK_SYNC(1)`; a processor on another clock writes with
the plain `toma(k, w)`, whose link synchronizes the block's bit on the
processor's side, and the block is left at `LINK_SYNC` 0, which
synchronizes the program's bit on its side. Up to v9.1 the block took the
program's bit and word in the same cycle, right only on one clock (GitHub
issue #64).

**The font** is "Modern DOS" 8x16 by Jayvee Enaguas (CC0 1.0), the ASCII
characters only, inside `myVGAText.sv` itself: the block is one file, with no
data file to point at. `Scripts/gen_vga_font.py` writes it from the original
font file and says where that comes from.

**Size** at 640 x 480, measured with Quartus 24.1 on a Cyclone IV E
(DE2-115) before #232, with `NUBITS` 8: 337 logic elements, 127 registers and 33,184 memory bits (the screen, 2,400 x 7 bits,
and the font, 2,048 x 8, both in memory blocks). A whole system with an
8-bit C± SAPHO, `myKeyPS2` and `myVGAText` takes 689 logic elements, with
the clock at up to 88 to 100 MHz (three fitter seeds; the keyboard's table
is the limit) for the 25 MHz asked. A 32-bit C++ SAPHO with `<iostream>`,
the two blocks and a PLL takes 3,174 logic elements and runs at up to 27.7
to 28.0 MHz, the limit being the SAPHO's own float ALU. These were measured
before `LINK_SYNC` and #182; at its default `LINK_SYNC` adds two registers
to each block, #182 changed the keyboard's filter and put `myVGAText`'s
two states in one bit, and #232 gave the screen its modes and history and
made the scan step its memory address a line at a time instead of
multiplying the line by 80. The block alone after #232, on the DE10-Nano's
Cyclone V (Quartus 23.1, `NUBITS` 32): 207 ALMs and 174.8 MHz at 640 x 480,
273 ALMs and 152.1 MHz at 1280 x 960 with 30 lines of history
([design/vga-text.md](design/vga-text.md), section 6). All these sizes
include the input register that left on 2026-12-26 (`NUBITS` + 1
flip-flops, below); the block was not measured alone again.

**The word is decoded as it comes.** Since #7 (2026-12-25) the SAPHO puts
the `toma` and `out_sig` words out of a register, so a block may decode them in
the cycle they arrive without lengthening the SAPHO's path. Before #7 the
word of a `toma_sync` link came straight out of the ALU, and the screen read
it through a register of its own (#6). With #7 that register no longer
changed the clock (44.4 against 44.5 MHz, a 32-bit system on Cyclone V) and
cost a cycle a word, so it left on 2026-12-26
([design/toma-and-cade-links.md](design/toma-and-cade-links.md), section 12).

**Reset** clears the screen (the whole memory: 2,400 cycles at 640 x 480). A word the program offers
meanwhile waits and is carried out after it. On reset the block's C bit
takes the program's T bit, so the block can be reset alone without taking
an old word for a new one.

Checked by `Scripts/hw/tb_vgatext.v`: the picture rebuilt from the output
pins as a monitor would (the timing, a glyph against the font, the cursor
blinking), every word and control code, the codes -126 to -1 ignored, the
cursor command, a scroll, a clear and how long each holds the program, the
outputs during and after reset, a word offered during the reset's clear, a
reset of the block alone, the screen memory never read past its end in the
visible window; at 640 x 480 and at 800 x 600 with three lines of history
(the dark lines below the text, -126 as far as the history goes, -125, a
character bringing the picture back). The regress pass `VGATEXT` runs
a C± and a C++ SAPHO of 8 bits, each with a keyboard and a screen, echoing
what a simulated keyboard types, and a 32-bit C++ SAPHO that uses
`<iostream>`. Design and decisions: [design/vga-text.md](design/vga-text.md).

## Screen through an ADV7513: `myADV7513Text`

The text screen of `myVGAText` on the HDMI connector of a board whose
transmitter is an Analog Devices ADV7513, as the DE10-Nano: the same words,
the same `toma` link, with the chip's own pins as outputs, plus the two I2C
pins with which the block sets the chip up after each reset. The block is tied to that chip:
the writes it makes are the ADV7513's registers, and the chip sends DVI,
picture only, with no sound and no InfoFrame. Another transmitter, or HDMI
made inside the FPGA, needs another block. A program written for `myVGAText` runs unchanged; the top
swaps the module and wires its outputs to the chip's pins. The block holds a `myVGAText`,
so the font, the words and the scan are the same file.

**Parameters.** `NUBITS`, `LINK_SYNC`, `RESOLUCAO` and `HIST_LINES`, as
`myVGAText`. `WAIT_BITS` (0, the mode's own wait) is for testbenches only.

**Pins.** `clk`, `rst`, `toma`, `dado` and `valeu`, as `myVGAText`, and the
ADV7513's (Dênis Magno, 2026-12-20: the top no longer maps the screen's
logic outputs to the chip):

| pin | direction | connect to |
|---|---|---|
| `tx_d[23:0]` | out | the chip's D: red, green and blue, 8 bits each, all of them the lit pixel (white on black), 0 outside the window |
| `tx_de` | out | its DE: 1 in the visible window |
| `tx_hs`, `tx_vs` | out | its HSYNC and VSYNC, with the mode's polarity |
| `tx_clk` | out | its CLK: the pixel clock inverted, so the chip samples in the middle of the pixel |
| `scl`, `sda` | inout | the ADV7513's I2C, open drain (the block pulls low or lets go; the board pulls up) |

**The chip's set-up.** 216 to 339 ms after reset, by mode (260 ms at
640 x 480; the chip needs 200), the block writes eleven registers
of the ADV7513 (I2C address 0x72): HPD taken as always high, power up, the
fixed registers the chip's programming guide requires, 8 bits a colour.
Everything else is the chip's default: 24-bit RGB with separate syncs in,
DVI out, the syncs passed through with the mode's polarity. The writes take
45 ms at 640 x 480; SCL runs at 7.9 kHz there (16 kHz at 1280 x 1024), one
quarter of a bit per video line, so the block needs no clock of its own. The ACK is not
read: if the monitor shows nothing, the set-up did not take.

**The board.** The DE10-Nano's top, as in
`Boards/DE10-Nano/hdmi_text/de10nano_hdmi.v`:

```verilog
myADV7513Text #(.NUBITS(8), .LINK_SYNC(1)) tela (
    .clk(clk), .rst(rst), .toma(toma_1), .dado(toma_dado), .valeu(valeu_1),
    .tx_d(HDMI_TX_D), .tx_de(HDMI_TX_DE), .tx_hs(HDMI_TX_HS), .tx_vs(HDMI_TX_VS),
    .tx_clk(HDMI_TX_CLK), .scl(I2C_SCL), .sda(I2C_SDA));
```

The screen keeps one bit a pixel, so the 24 bits of D are all the same;
colour would take another screen memory, not other outputs.

The pixel clock comes from a PLL at 25.175 MHz (the board gives 50 MHz);
another mode needs the PLL at that mode's clock and `.RESOLUCAO` on the
block.
`Boards/DE10-Nano/hdmi_text/` is a whole Quartus project: the top, the
PLL, the `.qsf` with the pins, an `.sdc` that times the outputs against the
chip's setup and hold, and a C++ program that writes a test card;
its `README.md` says how to build it.

**Size**, measured with Quartus 23.1 on the DE10-Nano's Cyclone V
(5CSEBA6U23I7), `NUBITS` 32, the block alone: 213 ALMs, 170 registers and
6 memory blocks, of which the I2C is 21 ALMs and 17 registers; Fmax 149
MHz, the screen's. The DE10-Nano example with an 8-bit C++ SAPHO takes 272
ALMs and runs at up to 88.7 MHz for the 25.18 MHz asked, the outputs to
the ADV7513 with 14 ns of setup slack and 17.8 ns of hold slack.

**Not yet checked on the board.** Simulated (`Scripts/hw/tb_adv7513text.v`:
the screen against a `myVGAText`, the eleven writes decoded from the bus
and timed, at 640 x 480 and 800 x 600; the regress pass `ADV7513TEXT`: the
test card on a whole system) and synthesized at 640 x 480. Dênis's own
version of 2026-12-08 ran on the DE10-Nano from 640 x 480 to 1280 x 960,
by his account. Design and what is open:
[design/adv7513-text.md](design/adv7513-text.md).

## Text from C++: `<iostream>` and `<cstdio>`

With the keyboard on link 0 and the screen on link 1, both on the
processor's clock (the wiring above), a C++ program needs no `cade_sync` or
`toma_sync` of its own:

```cpp
#include <iostream>
using namespace std;

int main()
{
    int n;
    cout << "n? ";
    cin >> n;                        // typed with echo and backspace, ended by Enter
    cout << "2n = " << n + n << endl;
    return 0;
}
```

`<cstdio>` gives `putchar`, `puts`, `getchar` and `fgets`. Other links, or
blocks on another clock, are set with `#define` before the `#include`. The
whole list, what `cin` and `cout` take and what they cost:
[The C++ language](language-cpp.md#text-on-the-keyboard-and-the-screen).
Design: [design/cpp-iostream.md](design/cpp-iostream.md).
