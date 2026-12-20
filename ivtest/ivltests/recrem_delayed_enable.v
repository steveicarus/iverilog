// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps

module sampled(input clk, d, rn, output reg q);
   wire dc, dd, dr;
   reg nr, nf, na;
   time tc, td, tr;

   initial begin nr = 0; nf = 0; na = 0; end
   always @(posedge dc or negedge dr)
     if (!dr) q <= 0; else q <= dd;
   always @(posedge dc) tc = $time;
   always @(posedge dd) td = $time;
   always @(posedge dr) tr = $time;
   specify
      $setuphold(posedge clk &&& (rn === 1'b1),
                 posedge d &&& (rn === 1'b1), 29, -2, nr,,, dc, dd);
      $setuphold(posedge clk &&& (rn === 1'b1),
                 negedge d &&& (rn === 1'b1), 19, 5, nf,,, dc, dd);
      $recrem(posedge rn, posedge clk, 0, 0, na,,, dr, dc);
   endspecify
endmodule

module tb;
   reg clk, d, later, rn, early, failed;
   wire a, b, c, z;
   sampled open_window(clk, d, early, a);
   sampled near_release(clk, d, rn, b);
   sampled hold_boundary(clk, later, rn, c);
   sampled no_shift(clk, d, rn, z);

   task watch_shifted;
      input [8*16-1:0] inst;
      input expect_setup;
      begin
         $rrc_watch(inst, "recrem", "rn", "posedge", "clk", "posedge",
                    -11, 0, 56, 56, "na", 1'b0, 0);
         if (expect_setup)
           $rrc_watch(inst, "setuphold", "clk", "posedge", "d", "posedge",
                      29, 29, -2, 0, "nr", 1'b0, 1, 1012);
         else
           $rrc_watch(inst, "setuphold", "clk", "posedge", "d", "posedge",
                      29, 29, -2, 0, "nr", 1'b0, 0);
         $rrc_watch(inst, "setuphold", "clk", "posedge", "d", "negedge",
                    19, 19, 5, 5, "nf", 1'b0, 0);
      end
   endtask

   initial begin
      failed = 0;
      $sdf_annotate("ivltests/recrem_delayed_enable.sdf",tb);
      // All three shifted clocks arrive at 1012. The data arrives one
      // tick before or after. Only the unshifted clock sees reset active.
      watch_shifted("tb.open_window", 1);
      watch_shifted("tb.near_release", 1);
      watch_shifted("tb.hold_boundary", 0);
      $rrc_watch("tb.no_shift", "recrem", "rn", "posedge", "clk", "posedge",
                 0, 0, 56, 56, "na", 1'b0, 1, 1010);
      $rrc_watch("tb.no_shift", "setuphold", "clk", "posedge", "d", "posedge",
                 29, 29, -2, 0, "nr", 1'b0, 0);
      $rrc_watch("tb.no_shift", "setuphold", "clk", "posedge", "d", "negedge",
                 19, 19, 5, 5, "nf", 1'b0, 0);
      $rrc_start;
      #100 clk = 0; d = 0; later = 0; rn = 0; early = 0;
      #300 early = 1;
      #596 d = 1;
      #2 later = 1;
      #2 clk = 1;
      #10 rn = 1;
      #20;
      if ({a,b,c,z} !== 4'b1100) begin
         $display("FAILED samples %b%b%b%b", a,b,c,z);
         failed = 1;
      end
      if (open_window.tc !== 1012 || open_window.td !== 1011 ||
          near_release.tc !== 1012 || near_release.td !== 1011 ||
          hold_boundary.tc !== 1012 || hold_boundary.td !== 1013 ||
          no_shift.tc !== 1000 || no_shift.td !== 999) begin
         $display("FAILED clock/data %0d/%0d %0d/%0d %0d/%0d %0d/%0d",
                 open_window.tc, open_window.td, near_release.tc, near_release.td,
                 hold_boundary.tc, hold_boundary.td, no_shift.tc, no_shift.td);
         failed = 1;
      end
      if (open_window.tr !== 400 || near_release.tr !== 1010 ||
          hold_boundary.tr !== 1010 || no_shift.tr !== 1010) begin
         $display("FAILED release %0d %0d %0d %0d", open_window.tr,
                 near_release.tr, hold_boundary.tr, no_shift.tr);
         failed = 1;
      end
      if (!failed) $rrc_finish;
      $finish(0);
   end
endmodule
