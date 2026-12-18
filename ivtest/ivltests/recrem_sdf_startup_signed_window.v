// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module window_ff(clk, d, rn);
   input clk, d, rn;
   wire dc, dd, dr;
   reg note;
   time release_time;
   initial note = 0;
   always @(posedge dr) release_time = $time;
   specify
      $setuphold(posedge clk, posedge d, 0, 0,,,, dc, dd);
      $setuphold(posedge clk, negedge d, 0, 0,,,, dc, dd);
      $recrem(posedge rn, posedge clk, 0, 0, note,,, dr, dc);
   endspecify
endmodule

module tb;
   reg clk, d, rn, failed;
   window_ff closed(clk, d, rn);
   window_ff rem(clk, d, rn);
   window_ff rec(clk, d, rn);

   task watch_data;
      input [8*9-1:0] inst;
      begin
         $rrc_watch(inst,"setuphold","clk","posedge","d","posedge",
                    0,0,0,0,"",1'bx,0);
         $rrc_watch(inst,"setuphold","clk","posedge","d","negedge",
                    0,0,0,0,"",1'bx,0);
      end
   endtask

   initial begin
      failed = 0;
      $sdf_annotate("ivltests/recrem_sdf_startup_signed_window.sdf", tb);
      watch_data("tb.closed");
      watch_data("tb.rem");
      watch_data("tb.rec");
      // All three requested 47/-47. Only the first still checks 47/0.
      $rrc_watch("tb.closed","recrem","rn","posedge","clk","posedge",
                 47,47,-47,0,"note",1'b0,1,4000);
      $rrc_watch("tb.rem","recrem","rn","posedge","clk","posedge",
                 47,47,-40,0,"note",1'b0,0);
      $rrc_watch("tb.rec","recrem","rn","posedge","clk","posedge",
                 60,60,-47,0,"note",1'b0,0);
      $rrc_start;
      clk = 0; d = 1; rn = 0;
      // Keeping the old 391 ps recovery would fail at the first clock.
      #2900 rn = 1;
      #100 clk = 1;
      #1;
      if (closed.release_time !== 2900 || rem.release_time !== 2941 ||
          rec.release_time !== 2948) begin
         $display("FAILED release times %0d %0d %0d", closed.release_time,
                  rem.release_time, rec.release_time);
         failed = 1;
      end
      #499 clk = 0; rn = 0;
      // The unshifted release violates recovery only on closed.
      #480 rn = 1;
      #20 clk = 1;
      #100;
      if (!failed) $rrc_finish;
      $finish;
   end
endmodule
