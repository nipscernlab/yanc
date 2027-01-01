// ----------------------------------------------------------------------------
// module to replace the use of Quartus FIFO IP -------------------------------
// ----------------------------------------------------------------------------
// The word on `data` is stored in the cycle `wrreq` is high (a SAPHO's `out`
// bus holds it in its `out_en` cycle only); `full` and `empty` come from the
// pointers alone, a write into a full FIFO is refused, and a word written
// can be read from the next cycle on (show-ahead: `q` is the oldest word).
// Holds LENGTH-1 words. LENGTH must be a power of two, at least 2: the
// pointers have $clog2(LENGTH) bits and wrap only at the power of two, so a
// LENGTH of 100 accepted 127 words and 27 of them read back wrong, with full,
// empty and usedw all coherent (#180). Any other LENGTH stops the elaboration below.
// docs/design/myfifo.md; checked by Scripts/hw/tb_fifo.v.

module myFIFO #(
    parameter int WORD   = 16,
    parameter int LENGTH = 128,
    parameter int ALMOST = 2
) (
    input  logic                      clk,
    input  logic [          WORD-1:0] data,
    input  logic                      rdreq,
    input  logic                      sclr,
    input  logic                      wrreq,
    output logic                      almost_empty,
    output logic                      empty,
    output logic                      full,
    output logic [          WORD-1:0] q,
    output logic [$clog2(LENGTH)-1:0] usedw
);

    // a LENGTH outside the rule names this module, which does not exist: the
    // elaboration stops there with the rule in its message. Yosys stops in synth or
    // hierarchy -check; hierarchy alone takes the missing module as an empty box
    // and goes on.
    generate
        if (LENGTH < 2 || LENGTH != (1 << $clog2(LENGTH))) begin : gen_length_check
            myFIFO_LENGTH_must_be_a_power_of_two_at_least_2 length_rule ();
        end
    endgenerate

    localparam int A = $clog2(LENGTH);  // address bits

    logic [WORD-1:0] mem[LENGTH];

    logic [A-1:0] addr_w = '0;
    logic [A-1:0] addr_r = '0;

    always_ff @(posedge clk) begin
        if (sclr) addr_w <= '0;
        else if (wrreq & !full) begin
            mem[addr_w] <= data;
            addr_w <= addr_w + 1'b1;
        end
    end

    always_ff @(posedge clk) begin
        if (sclr) addr_r <= '0;
        else if (rdreq & !empty) addr_r <= addr_r + 1'b1;
    end

    // show-ahead: q is the oldest word. Quartus absorbs addr_r into the RAM and
    // adds pass-through logic for a read and a write of one address (Warning
    // 276020): it is needed, since a word written into an empty FIFO is read
    // in the next cycle (tb_fifo.v case C3 fails without it; #8)
    assign q            = mem[addr_r];

    assign full         = (addr_w + 1'b1 == addr_r);
    assign empty        = (addr_w == addr_r);
    assign usedw        = addr_w - addr_r;
    assign almost_empty = (32'(usedw) < ALMOST);

endmodule
