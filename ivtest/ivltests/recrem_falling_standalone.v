// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module tb;
   reg gate, d, rn, other_n, q, np, nn, nr, ns, nm, failed;
   wire dg, dd, dr;
   time closed_at, released_at;

   always @(dg or dd or dr)
     if (!dr) q <= 0; else if (dg) q <= dd;
   always @(negedge dg) closed_at = $time;
   always @(posedge dr) released_at = $time;

   specify
      $setuphold(negedge gate, posedge d, 0, 0, np,,, dg, dd);
      $setuphold(negedge gate, negedge d, 0, 0, nn,,, dg, dd);
      $recrem(posedge rn, negedge gate, 60, -40, nr,,, dr, dg);
`ifdef SHARED_RELEASE
      $recovery(posedge rn, negedge gate, 30, ns);
`else
      $recovery(posedge other_n, negedge gate, 30, ns);
`endif
      $removal(posedge other_n, negedge gate, 30, nm);
   endspecify

   initial begin
      failed=0; np=0; nn=0; nr=0; ns=0; nm=0;
      gate=1; d=1; rn=0; other_n=0;
      #1;
      $rrc_watch("tb","setuphold","gate","negedge","d","posedge",0,0,0,0,"np",1'b0,0);
      $rrc_watch("tb","setuphold","gate","negedge","d","negedge",0,0,0,0,"nn",1'b0,0);
`ifdef SHARED_RELEASE
      $rrc_watch("tb","recrem","rn","posedge","gate","negedge",60,60,0,0,"nr",1'b0,1,1000);
      $rrc_watch("tb","recovery","rn","posedge","gate","negedge",30,30,"ns",1'b0,1,1000);
`else
      $rrc_watch("tb","recrem","rn","posedge","gate","negedge",60,60,-40,0,"nr",1'b0,0);
      $rrc_watch("tb","recovery","other_n","posedge","gate","negedge",30,30,"ns",1'b0,1,1000);
`endif
      $rrc_watch("tb","removal","other_n","posedge","gate","negedge",30,30,"nm",1'b0,1,1006);
      $rrc_start;

      // The standalone checks see gaps of 20 ps before and 6 ps after closing.
      #979 rn=1; other_n=1;
      #10 other_n=0;
      #10 gate=0;
      #6 other_n=1;
      #44;
      if (closed_at !== 1000) begin
         $display("FAILED clock at %0d",closed_at);
         failed=1;
      end
`ifdef SHARED_RELEASE
      if (released_at !== 980 || q !== 1) begin
`else
      if (released_at !== 1021 || q !== 0) begin
`endif
         $display("FAILED release at %0d, Q=%b",released_at,q);
         failed=1;
      end
      if (!failed) $rrc_finish;
      $finish;
   end
endmodule
