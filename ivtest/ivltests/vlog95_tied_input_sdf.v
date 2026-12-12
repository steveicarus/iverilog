// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps

module rr_latch(input gate, data, reset_n, A, output reg q);
   wire dr, dg;
   reg nr;
   initial nr = 0;
   always @(dr or dg or data)
     if (!dr) q <= 0; else if (dg) q <= data;
   specify
      $recrem(posedge reset_n, negedge gate, 2, 3, nr,,, dr, dg);
   endspecify
endmodule

module other_latch(input gate, data, reset_n, A, output reg q);
   reg nr;
   initial nr = 0;
   always @(reset_n or gate or data)
     if (!reset_n) q <= 0; else if (gate) q <= data;
   specify
      $recrem(posedge reset_n, negedge gate, 2, 3, nr);
   endspecify
endmodule

module tb;
   reg gate, data, early_reset, late_reset, aux;
   wire qe, ql, qp;
   // The tied instance comes first. Reusing a body that drives dr from
   // A would release the second latch at 700 ps instead of 1006 ps.
   rr_latch early(gate, data, early_reset, early_reset, qe);
   rr_latch late_cell(gate, data, late_reset, aux, ql);
   other_latch peer(gate, data, early_reset, aux, qp);

   initial begin
      $sdf_annotate("ivltests/vlog95_tied_input_sdf.sdf", tb);
      #1;
      $rrc_watch("tb.early", "recrem", "reset_n", "posedge", "gate", "negedge",
                 60, 60, 10, 10, "nr", 1'b0, 1, 1000);
      $rrc_watch("tb.late_cell", "recrem", "reset_n", "posedge", "gate", "negedge",
                 60, 60, 10, 10, "nr", 1'b0, 1, 1006);
      $rrc_watch("tb.peer", "recrem", "reset_n", "posedge", "gate", "negedge",
                 2, 2, 3, 3, "nr", 1'b0, 0);
      $rrc_start;
      #99 data = 1; gate = 1; early_reset = 0; late_reset = 0; aux = 0;
      #600 aux = 1;
      #250 early_reset = 1;
      #50 gate = 0;
      #6 late_reset = 1;
      #1;
      if ({qe, ql, qp} !== 3'b101)
         $display("FAILED latch outputs %b%b%b", qe, ql, qp);
      else
         $rrc_finish;
      $finish(0);
   end
endmodule
