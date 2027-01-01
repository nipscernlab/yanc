module addr_dec #(
    parameter int NPORT = 4
) (
    input  logic                     valid_in,
    input  logic [$clog2(NPORT)-1:0] index,
    output logic [        NPORT-1:0] valid_out
);

    always_comb
        for (int i = 0; i < NPORT; i++) valid_out[i] = valid_in & (index == i[$clog2(NPORT)-1:0]);

endmodule
