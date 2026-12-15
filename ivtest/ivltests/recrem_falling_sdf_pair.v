// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ns/10ps
module latch_cell(input gate, data, reset_n, other_n, output reg q, output release_seen);
   wire dg, dd, dr;
   reg n0, n1, nr, ns, nm;
   initial begin n0=0; n1=0; nr=0; ns=0; nm=0; end
   assign release_seen = dr;
   always @(dr or dg or dd)
     if (!dr) q <= 0; else if (dg) q <= dd;
   specify
      $setuphold(negedge gate, posedge data, 0, 0, n0,,, dg, dd);
      $setuphold(negedge gate, negedge data, 0, 0, n1,,, dg, dd);
      $recrem(posedge reset_n, negedge gate, 0, 0, nr,,, dr, dg);
      $recovery(posedge other_n, negedge gate, 0.020, ns);
      $removal(posedge other_n, negedge gate, 0.020, nm);
   endspecify
endmodule

`timescale 1ps/1ps
module tb;
   reg gate, data, early_reset, late_reset, other_n;
   wire early_q, late_q, early_dr, late_dr;
   time early_at, late_at;
   reg failed;
   latch_cell early(gate,data,early_reset,other_n,early_q,early_dr);
   latch_cell late_cell(gate,data,late_reset,other_n,late_q,late_dr);
   always @(posedge early_dr) early_at = $time;
   always @(posedge late_dr) late_at = $time;
   // The standalone checks share only the gate. They see the raw clock.
   initial begin
      #100 other_n=0;
      #19885 other_n=1;
      #5 other_n=0;
      #16 other_n=1;
   end

   initial begin
      failed=0;
      $sdf_annotate("ivltests/recrem_falling_sdf_pair.sdf",tb);
      #1;
      $rrc_watch("tb.early","setuphold","gate","negedge","data","posedge",0,0,0,0,"n0",1'b0,0);
      $rrc_watch("tb.early","setuphold","gate","negedge","data","negedge",0,0,0,0,"n1",1'b0,0);
      $rrc_watch("tb.early","recrem","reset_n","posedge","gate","negedge",0.060,60,-0.040,0,"nr",1'b0,1,20000);
      $rrc_watch("tb.early","recovery","other_n","posedge","gate","negedge",0.020,20,"ns",1'b0,1,20000);
      $rrc_watch("tb.early","removal","other_n","posedge","gate","negedge",0.020,20,"nm",1'b0,1,20006);
      $rrc_watch("tb.late_cell","setuphold","gate","negedge","data","posedge",0,0,0,0,"n0",1'b0,0);
      $rrc_watch("tb.late_cell","setuphold","gate","negedge","data","negedge",0,0,0,0,"n1",1'b0,0);
      $rrc_watch("tb.late_cell","recrem","reset_n","posedge","gate","negedge",0.060,60,-0.040,0,"nr",1'b0,0);
      $rrc_watch("tb.late_cell","recovery","other_n","posedge","gate","negedge",0.020,20,"ns",1'b0,1,20000);
      $rrc_watch("tb.late_cell","removal","other_n","posedge","gate","negedge",0.020,20,"nm",1'b0,1,20006);
      $rrc_start;
      #99 data=1; gate=1; early_reset=0; late_reset=0;
      #19850 early_reset=1;
      #30 late_reset=1;
      #20 gate=0;
      #1000;
      if (early_at !== 19991 || early_q !== 1) begin
         $display("FAILED early release at %0d, Q=%b",early_at,early_q);
         failed=1;
      end
      if (late_at !== 20021 || late_q !== 0) begin
         $display("FAILED late release at %0d, Q=%b",late_at,late_q);
         failed=1;
      end
      if (!failed) $rrc_finish;
      $finish;
   end
endmodule
