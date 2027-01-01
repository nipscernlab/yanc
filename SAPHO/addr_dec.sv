module addr_dec #(
    parameter int NPORT = 4
) (
    input  logic                     valid_in,
    input  logic [$clog2(NPORT)-1:0] index,
    output logic [        NPORT-1:0] valid_out
);

    localparam int IW = $clog2(NPORT);

    always_comb for (int i = 0; i < NPORT; i++) valid_out[i] = valid_in & (index == IW'(i));

endmodule
