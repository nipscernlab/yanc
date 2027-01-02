// What SystemVerilog adds to the Verilog vhdlcomp takes (#290), for
// vhdl_all.sh: the module drives itself, and y must be the same in VHDL.
// verilog_lint: waive package-filename (the package and its module share a file)
package sv1_pkg;
    parameter int WIDE = 12;
    localparam logic [7:0] ONES = '1;
    typedef enum logic [2:0] {
        OP_ADD,
        OP_SUB,
        OP_AND  = 3'd4,
        OP_PASS
    } op_t;
    typedef logic signed [WIDE-1:0] word_t;
    typedef logic [WIDE-1:0] uword_t;
    function automatic int biggest(input int a, input int b);
        if (a > b) return a;
        return b;
    endfunction : biggest
endpackage : sv1_pkg

module sv1 #(
    parameter int N = 5,
    parameter logic [3:0] STEP = '1,
    parameter bit USE_SUB = 1'b1
) (
    input logic clk,
    output logic [31:0] y = '0
);
    localparam int DEPTH = sv1_pkg::biggest(N, 6);
    typedef enum {
        IDLE,
        RUN,
        LAST
    } state_t;

    logic [15:0] lfsr = 16'hACE1;
    sv1_pkg::op_t op;
    sv1_pkg::word_t a, b, r;
    state_t state = IDLE;
    logic [7:0] mem[DEPTH];
    logic [7:0] q = '1;
    logic [70:0] wide = '1;
    logic [3:0] count = '0;
    int unsigned total = 0;

    always_ff @(posedge clk) begin : drive
        lfsr  <= {lfsr[14:0], lfsr[15] ^ lfsr[13] ^ lfsr[12] ^ lfsr[10]};
        count <= count + STEP;
        wide  <= lfsr[3] ? '1 : {wide[69:0], lfsr[0]};
        total <= total + 32'(r[7:0]);
    end : drive

    assign op = sv1_pkg::op_t'(lfsr[2:0]);
    assign a  = lfsr[11:0];
    assign b  = sv1_pkg::WIDE'(lfsr[15:10]);

    always_comb begin
        r = '0;
        unique case (op)
            sv1_pkg::OP_ADD:  r = a + b;
            sv1_pkg::OP_SUB:  r = USE_SUB ? a - b : '1;
            sv1_pkg::OP_AND:  r = a & sv1_pkg::uword_t'(lfsr[15:4]);
            sv1_pkg::OP_PASS: r = a >>> 2;
            default:          r = '1;
        endcase
    end

    always_ff @(posedge clk) begin
        unique case (state)
            IDLE:    if (lfsr[0]) state <= RUN;
            RUN:     state <= LAST;
            default: state <= IDLE;
        endcase
    end

    initial for (int i = 0; i < DEPTH; i++) mem[i] = 8'(i * 3);
    always_ff @(posedge clk) begin
        if (lfsr[5] && lfsr[2:0] < DEPTH) mem[lfsr[2:0]] <= lfsr[13:6] ^ sv1_pkg::ONES;
        q <= lfsr[9:7] < DEPTH ? mem[lfsr[9:7]] : '0;
    end

    logic [N-1:0] lane;
    for (genvar g = 0; g < N; g++) begin : gen_lane
        sv1_lane #(
            .K(g)
        ) u_lane (
            .clk,
            .d(lfsr),
            .q(lane[g])
        );
    end : gen_lane

    logic all_lanes;
    always_comb begin
        all_lanes = 1'b1;
        for (int i = 0; i < N; i++) all_lanes = all_lanes & lane[i];
    end

    if (USE_SUB) begin : gen_mark
        logic mark;
        assign mark = lane == '1;
    end else begin : gen_no_mark
        logic mark;
        assign mark = 1'b0;
    end

    always_ff @(posedge clk)
        y <= {state[1:0], gen_mark.mark, all_lanes, count, q, 4'(lane), r}
             ^ {total[15:0], wide[70:55]};
endmodule : sv1

module sv1_lane #(
    parameter int K = 0
) (
    input logic clk,
    input logic [15:0] d,
    output logic q = '1
);
    always_ff @(posedge clk) q <= d[K] | d[K+4];
endmodule
