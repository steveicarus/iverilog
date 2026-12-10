// Copyright (c) 2026 Zherui Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module incompatible(input C, D, R, output DD);
  reg nr, nf;
  wire dc;
  initial begin nr=0; nf=0; end
  specify
    $setuphold(posedge C &&& R, posedge D, 20,-4,nr,,,dc,DD);
    $setuphold(posedge C, negedge D, 2,3,nf,,,dc,DD);
  endspecify
endmodule

module tb;
  reg c, d, r;
  wire static_dd, startup_dd, late_dd;
  incompatible from_hdl(c,d,r,static_dd), startup(c,d,r,startup_dd), late(c,d,r,late_dd);
  initial begin
    // The proposed five-tick transport exceeds the sibling's SETUP of two.
    // Static HDL can approximate the qualified HOLD. The SDF update at time zero must
    // leave both limits intact, including the requested 20 -> 23 change.
    $sdf_annotate("ivltests/setuphold_cond_signed_limits.sdf",startup);
    #1;
    // An already unsigned qualified object keeps its legacy late approximation.
    $sdf_annotate("ivltests/setuphold_cond_signed_limits.sdf",late);
    $shc_watch("tb.from_hdl","setuphold","C","posedge","D","posedge",20,20,0,0,"nr",1'b0,0);
    $shc_watch("tb.from_hdl","setuphold","C","posedge","D","negedge",2,2,3,3,"nf",1'b0,0);
    $shc_watch("tb.startup","setuphold","C","posedge","D","posedge",20,20,0,0,"nr",1'b0,0);
    $shc_watch("tb.late","setuphold","C","posedge","D","posedge",23,23,0,0,"nr",1'b0,0);
    $shc_watch("tb.startup","setuphold","C","posedge","D","negedge",2,2,3,3,"nf",1'b0,0);
    $shc_watch("tb.late","setuphold","C","posedge","D","negedge",2,2,3,3,"nf",1'b0,0);
    $shc_start;
    #4 r=0; d=0;
    #15 d=1;
    #1;
    if ({static_dd,startup_dd,late_dd} !== 3'b111) begin $display("FAILED: data delayed"); $finish; end
    $shc_finish;
    $finish;
  end
endmodule
