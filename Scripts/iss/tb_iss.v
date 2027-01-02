`timescale 1ns / 1ps
// The RTL side of the instruction-set simulator's comparison (#32): runs a
// generated processor and prints, cycle by cycle, what Scripts/iss/sapho_iss.c
// prints for the same program:
//
//     <cycle> F <addr>          the instruction address fetched
//     <cycle> W <addr> <word>   a data-memory write
//     <cycle> I <port>          an input read
//     <cycle> O <port> <word>   an output
//     <cycle> D <words>         the data stack's depth, when it changes
//     <cycle> R <words>         the instruction stack's depth, when it changes
//     <cycle> T <link> <word>   the partner of a TOM link takes the word offered
//
// The depths are the stacks' own counters (fl_cnt, simulation only): a word
// left on a stack shows here even when no instruction ever reads it.
// Cycle 0 is the first cycle after the first clock edge out of reset. The
// signals are read in the middle of each cycle (falling edge), from the
// generated top (<proc>.v), whose simulation wires carry the fetch address and
// the memory write (YANC_SIM_VIS: Icarus defines it, Verilator gets
// +define+YANC_TRACE).
//
// Defines: PROC (the processor's module), PINST (its processor instance,
// dut.p_<proc>), NU (NUBITS), NI and NO (the widths of its req_in and out_en
// ports), CAL when it has an instruction stack, ITR when it has an interrupt
// (#ITRAD). Links 0 to 2 (#222): T0..T2 when the top has toma_k, C0..C2 when
// it has cade_k, TOMD when it has toma_dado, and LT and LC the same as masks
// (bit k: link k). Plusargs: +N=<cycles> to run, +T=<file> to write, +ITR0=<c>
// to +ITR7=<c>: the cycles in which the interrupt pin is high, +LS=<salt>:
// the salt of the links' partner (sapho_iss.c's -l), +P=<file>: the partner
// read from a file instead (sapho_iss.c's -p, whose comment gives the format).
//
// The partner of every link is modelled below as sapho_iss.c models it, on
// this clock: on a TOM link it takes each word offered lk_delay cycles after
// it sees my T differ from its C, on a CAD link it offers lk_word lk_delay
// cycles after it sees my C equal to its T.
`ifndef LT
`define LT 3'b000
`endif
`ifndef LC
`define LC 3'b000
`endif
module tb_iss;

    reg clk = 0, rst = 1, itr = 0;
    always #5 clk = ~clk;

    wire [   31:0] in_w;
    wire [`NU-1:0] out;
    wire [`NI-1:0] req_in;
    wire [`NO-1:0] out_en;

    // the links: my bits (toma_k, cade_k), the partner's (valeu_k, taqui_k) and
    // its words (cade_dado_k)
    wire [2:0] lt, lc;
    reg [2:0] pc = 0, pt = 0;
    reg [`NU-1:0] pd0 = 0, pd1 = 0, pd2 = 0;
    wire    [`NU-1:0] tdado;
    integer           pf = 0;  // 1: the partner comes from a file (+P)
    wire    [    2:0] pq = (pf != 0) ? ~lc : pt;  // a partner file offers always

    // a top has an itr port only with #ITRAD (define ITR then)
    // the optional ports first: the formatter reads no list that ends inside an `ifdef
    `PROC dut (
`ifdef ITR
        .itr(itr),
`endif
`ifdef T0
        .toma_0(lt[0]),
        .valeu_0(pc[0]),
`endif
`ifdef T1
        .toma_1(lt[1]),
        .valeu_1(pc[1]),
`endif
`ifdef T2
        .toma_2(lt[2]),
        .valeu_2(pc[2]),
`endif
`ifdef C0
        .cade_0(lc[0]),
        .taqui_0(pq[0]),
        .cade_dado_0(pd0),
`endif
`ifdef C1
        .cade_1(lc[1]),
        .taqui_1(pq[1]),
        .cade_dado_1(pd1),
`endif
`ifdef C2
        .cade_2(lc[2]),
        .taqui_2(pq[2]),
        .cade_dado_2(pd2),
`endif
`ifdef TOMD
        .toma_dado(tdado),
`endif
        .clk(clk),
        .rst(rst),
        .in_sig(in_w[`NU-1:0]),
        .out_sig(out),
        .req_in(req_in),
        .out_en(out_en)
    );

    // the input: the k-th read of the run at port p, as sapho_iss.c's iss_in
    function automatic [31:0] iss_in(input logic [31:0] k, input logic [31:0] p);
        reg [31:0] h;
        begin
            h = (k * 32'd2654435761) ^ (p * 32'd40503);
            h = h ^ (h >> 15);
            h = h * 32'd2246822519;
            h = h ^ (h >> 13);
            if (h[1:0] == 2'd0) iss_in = ((h >> 8) % 33) - 16;
            else iss_in = h;
        end
    endfunction

    // the links' partner, as sapho_iss.c's lk_hash, lk_delay and lk_word
    reg [31:0] lsalt = 0;

    function automatic [31:0] lk_hash(input logic [31:0] a, input logic [31:0] b);
        reg [31:0] h;
        begin
            h = (a * 32'd2654435761) ^ (b * 32'd40503) ^ 32'h9e3779b9;
            h = h ^ (h >> 15);
            h = h * 32'd2246822519;
            h = h ^ (h >> 13);
            lk_hash = h;
        end
    endfunction

    function automatic integer lk_delay(input logic [31:0] j, input integer k, input integer dir);
        reg [31:0] h;
        begin
            h = lk_hash(j ^ (lsalt * 32'd7919), 32'd64 + 4 * k + dir);
            if (h[1:0] == 2'd0) lk_delay = 0;
            else lk_delay = ((h >> 8) % 6) + 1;
        end
    endfunction

    reg [31:0] nin = 0;
    assign in_w = iss_in(nin, {31'd0, dut.addr_in});
    always @(posedge clk) if (!rst && dut.proc_req_in) nin <= nin + 1;

    // the interrupt cycles
    integer nitr = 0, itrc[8], iv, ncyc, fd;
    reg [8*256-1:0] tfile;

    function automatic integer in_itr(input integer c);
        integer q;
        begin
            in_itr = 0;
            for (q = 0; q < nitr; q = q + 1) if (itrc[q] == c) in_itr = 1;
        end
    endfunction

    integer cnext = 0;  // the cycle the next rising edge starts
    reg     run = 0;

    // the partner read from a file (+P): what it serves, its records and answers
    integer f_lat                                               [3];
    reg [2:0] f_tom = 0, f_cad = 0, f_trig = 0, f_ask = 0;
    integer ri_r[4096], ri_j[4096], an_k[4096], an_j[4096];
    reg [31:0] ri_w[4096], an_i[4096], an_w[4096];
    integer nrec = 0, nri = 0, nan = 0, rnext = 0, pfd, pk, pa, pj, q;
    reg [31:0] pw, pi;
    reg [  8*8-1:0] tok;
    reg [8*256-1:0] pfile;

    initial
        if ($value$plusargs("P=%s", pfile)) begin
            pf  = 1;
            pfd = $fopen(pfile, "r");
            while ($fscanf(
                pfd, "%s", tok
            ) == 1) begin
                if (tok == "tom") begin
                    q = $fscanf(pfd, "%d %d", pk, pa);
                    f_tom[pk] = 1;
                    f_lat[pk] = pa;
                end else if (tok == "cad") begin
                    q = $fscanf(pfd, "%d", pk);
                    f_cad[pk] = 1;
                end else if (tok == "trig") begin
                    q = $fscanf(pfd, "%d", pk);
                    f_trig[pk] = 1;
                end else if (tok == "ask") begin
                    q = $fscanf(pfd, "%d", pk);
                    f_ask[pk] = 1;
                end else if (tok == "rec") nrec = nrec + 1;
                else if (tok == "set") begin
                    q = $fscanf(pfd, "%d %h", pj, pw);
                    ri_r[nri] = nrec - 1;
                    ri_j[nri] = pj;
                    ri_w[nri] = pw;
                    nri = nri + 1;
                end else if (tok == "ans") begin
                    q = $fscanf(pfd, "%d %h %d %h", pk, pi, pj, pw);
                    an_k[nan] = pk;
                    an_i[nan] = pi;
                    an_j[nan] = pj;
                    an_w[nan] = pw;
                    nan = nan + 1;
                end
            end
            $fclose(pfd);
        end

    // per link k: on a TOM link the partner takes (take), on a CAD link the
    // seeded partner offers (offer) at the end of this cycle; it acts on the
    // edges that end cycle 0 on
    integer pdt[3], pdc[3];
    reg [31:0] pjt[3], pjc[3];
    wire [2:0] take, offer;
    genvar gk;
    generate
        for (gk = 0; gk < 3; gk = gk + 1) begin : g_lk
            initial begin
                pdt[gk] = 0;
                pdc[gk] = 0;
                pjt[gk] = 0;
                pjc[gk] = 0;
            end
            assign take [gk] = ((`LT >> gk & 1'b1) && (pf == 0 || f_tom[gk])) ?
                       (lt[gk] != pc[gk]) && pdt[gk] == ((pf != 0) ? f_lat[gk] : lk_delay(
                pjt[gk], gk, 0
            )) : 1'b0;
            assign offer[gk] = ((`LC >> gk & 1'b1) && pf == 0) ?
                       (lc[gk] == pt[gk]) && pdc[gk] == lk_delay(
                pjc[gk], gk, 1
            ) : 1'b0;
            always @(posedge clk)
                if (run) begin
                    if ((`LT >> gk & 1'b1) && (pf == 0 || f_tom[gk]) && lt[gk] != pc[gk]) begin
                        if (take[gk]) begin
                            pc[gk]  <= ~pc[gk];
                            pjt[gk] <= pjt[gk] + 1;
                            pdt[gk] <= 0;
                        end else pdt[gk] <= pdt[gk] + 1;
                    end
                    if ((`LC >> gk & 1'b1) && pf == 0 && lc[gk] == pt[gk]) begin
                        if (offer[gk]) begin
                            pt[gk]  <= ~pt[gk];
                            pjc[gk] <= pjc[gk] + 1;
                            pdc[gk] <= 0;
                        end else pdc[gk] <= pdc[gk] + 1;
                    end
                end
        end
    endgenerate

    // the words on the CAD links: the seeded partner's next word when it offers;
    // from a file, the next record when a trigger link takes a word, then the
    // answers to the word taken on an ask link, link by link as sapho_iss.c
    reg [`NU-1:0] nd[3];
    integer lk_i, lk_q;
    always @(posedge clk)
        if (run) begin
            nd[0] = pd0;
            nd[1] = pd1;
            nd[2] = pd2;
            for (lk_i = 0; lk_i < 3; lk_i = lk_i + 1) begin
                if (offer[lk_i]) nd[lk_i] = iss_in(pjc[lk_i] ^ (lsalt * 32'd7919), 32'd16 + lk_i);
                if (take[lk_i] && pf != 0) begin
                    if (f_trig[lk_i] && rnext < nrec) begin
                        for (lk_q = 0; lk_q < nri; lk_q = lk_q + 1)
                        if (ri_r[lk_q] == rnext) nd[ri_j[lk_q]] = ri_w[lk_q];
                        rnext = rnext + 1;
                    end
                    if (f_ask[lk_i])
                        for (lk_q = 0; lk_q < nan; lk_q = lk_q + 1)
                        if (an_k[lk_q] == lk_i && an_i[lk_q][`NU-1:0] == tdado)
                            nd[an_j[lk_q]] = an_w[lk_q];
                end
            end
            pd0 <= nd[0];
            pd1 <= nd[1];
            pd2 <= nd[2];
        end

    initial begin
        if (!$value$plusargs("N=%d", ncyc)) ncyc = 1000;
        if (!$value$plusargs("T=%s", tfile)) tfile = "rtl.trace";
        if ($value$plusargs("ITR0=%d", iv)) begin
            itrc[0] = iv;
            nitr = 1;
        end
        if ($value$plusargs("ITR1=%d", iv)) begin
            itrc[1] = iv;
            nitr = 2;
        end
        if ($value$plusargs("ITR2=%d", iv)) begin
            itrc[2] = iv;
            nitr = 3;
        end
        if ($value$plusargs("ITR3=%d", iv)) begin
            itrc[3] = iv;
            nitr = 4;
        end
        if ($value$plusargs("ITR4=%d", iv)) begin
            itrc[4] = iv;
            nitr = 5;
        end
        if ($value$plusargs("ITR5=%d", iv)) begin
            itrc[5] = iv;
            nitr = 6;
        end
        if ($value$plusargs("ITR6=%d", iv)) begin
            itrc[6] = iv;
            nitr = 7;
        end
        if ($value$plusargs("ITR7=%d", iv)) begin
            itrc[7] = iv;
            nitr = 8;
        end
        if ($value$plusargs("LS=%d", iv)) lsalt = iv;
        fd = $fopen(tfile, "w");
        repeat (3) @(posedge clk);
        @(negedge clk) rst = 0;
    end

    // a rising edge out of reset starts cycle cnext; the interrupt pin is set
    // just after it, for that cycle
    always @(posedge clk)
        if (!rst) begin
            run <= 1'b1;
            #1;
            itr   = in_itr(cnext);
            cnext = cnext + 1;
            if (cnext > ncyc) begin
                $fclose(fd);
                $finish;
            end
        end

    integer last_d = -1, last_r = -1;

    always @(negedge clk)
        if (run) begin
            if (`PINST.core.sp.fl_cnt != last_d) begin
                $fdisplay(fd, "%0d D %0h", cnext - 1, `PINST.core.sp.fl_cnt);
                last_d = `PINST.core.sp.fl_cnt;
            end
`ifdef CAL
            if (`PINST.core.instr_fetch.g_isp_blk.isp.fl_cnt != last_r) begin
                $fdisplay(fd, "%0d R %0h", cnext - 1, `PINST.core.instr_fetch.g_isp_blk.isp.fl_cnt);
                last_r = `PINST.core.instr_fetch.g_isp_blk.isp.fl_cnt;
            end
`else
            if (last_r != 0) begin
                $fdisplay(fd, "%0d R 0", cnext - 1);
                last_r = 0;
            end
`endif
            $fdisplay(fd, "%0d F %0h", cnext - 1, dut.pc_sim_val);
            // the word written is the data memory's input, not the output pins': they
            // were one signal until the burst out put its words on the pins alone (#242)
            if (dut.mem_wr)
                $fdisplay(fd, "%0d W %0h %0h", cnext - 1, dut.mem_addr_wr, `PINST.mem_data_wr);
            if (dut.proc_req_in) $fdisplay(fd, "%0d I %0h", cnext - 1, dut.addr_in);
            if (dut.proc_out_en) $fdisplay(fd, "%0d O %0h %0h", cnext - 1, dut.addr_out, out);
            for (iv = 0; iv < 3; iv = iv + 1)
            if (take[iv]) $fdisplay(fd, "%0d T %0h %0h", cnext - 1, iv, tdado);
        end

endmodule
