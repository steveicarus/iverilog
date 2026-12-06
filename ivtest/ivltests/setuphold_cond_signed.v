// Copyright (c) 2026 Zherui Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module qualified_ff(input C, D, R, E, output reg Q);
  reg nr, nf;
  wire dc, dd;
  initial begin nr=0; nf=0; end
  always @(posedge dc) Q <= dd;
  specify
`ifdef SDF_AT_START
`define RISE_PAIR 0,0
`define FALL_PAIR 0,0
`else
`define RISE_PAIR 20,-4
`define FALL_PAIR 24,-2
`endif
    $setuphold(posedge C &&& R, posedge D &&& E, `RISE_PAIR, nr,,,dc,dd);
    $setuphold(posedge C &&& R, negedge D, `FALL_PAIR, nf,,,dc,dd);
  endspecify
`undef RISE_PAIR
`undef FALL_PAIR
endmodule

module tb;
  reg c, d, r, e;
  wire q;
  qualified_ff u(c, d, r, e, q);
  initial begin
`ifdef SDF_AT_START
    $sdf_annotate("ivltests/setuphold_cond_signed.sdf", u);
`endif
    #1;
    $shc_population("tb.u", 2);
    $shc_watch("tb.u","setuphold","C","posedge","D","posedge",20,20,-4,0,"nr",1'b0,1,110);
    $shc_watch("tb.u","setuphold","C","posedge","D","negedge",24,24,-2,0,"nf",1'b0,1,212);
    $shc_start;
    #9 c=0; d=0; e=0; r=1;
    #90 d=1;
    #2 c=1;
    #1;
    if (u.dd !== 0 || q !== 0) begin $display("FAILED: early data"); $finish; end
    e=1;
    #1 c=0;
    #2;
    if (u.dd !== 1) begin $display("FAILED: missing delayed data"); $finish; end
    // D rose with E low but arrived at 105 with E high: callback at 110.
    #4 c=1;
    #1;
    if (q !== 1) begin $display("FAILED: missed sampled data"); $finish; end
    c=0;
    #84 d=0;
    // The falling D shares the 5 tick delay; ignoring the rising branch
    // would deliver it at 198, not at 200.
    #4;
    if (u.dd !== 1) begin $display("FAILED: wrong shared delay"); $finish; end
    #2;
    if (u.dd !== 0) begin $display("FAILED: missing falling data"); $finish; end
    #11 c=1;
    #1 c=0; r=0; d=1;
    #6 c=1; // qualified reference disabled; Q still samples the delivered D
    #1;
    if (q !== 1) begin $display("FAILED: qualifier gated Q"); $finish; end
    $shc_finish;
    $finish;
  end
endmodule
