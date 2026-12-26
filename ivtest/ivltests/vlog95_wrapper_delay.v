// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps

module delay_leaf #(parameter LATENCY = 3) (input a, output q);
   assign #(LATENCY) q = a;
endmodule

// Reusing this definition must preserve the two child overrides.
// Changing its module name would make the wildcard SDF miss both checks.
module checked(input a, output q, output reg n);
   delay_leaf u(a, q);
   initial n = 0;
   specify
      $width(posedge a, 2, 0, n);
   endspecify
endmodule

module tb;
   reg a, failed;
   wire f, s, fn, sn;
   checked first(a, f, fn), second(a, s, sn);
   defparam second.u.LATENCY = 9;

   integer rise_f, rise_s, fall_f, fall_s, width_f, width_s;
   always @(posedge f) rise_f = $time;
   always @(posedge s) rise_s = $time;
   always @(negedge f) fall_f = $time;
   always @(negedge s) fall_s = $time;
   always @(posedge fn) width_f = $time;
   always @(posedge sn) width_s = $time;

   initial begin
      failed = 0;
      $sdf_annotate("ivltests/vlog95_wrapper_delay.sdf", tb);
      #2 a = 0;
      #18 a = 1;
      #10 a = 0;
      #15;
      if (rise_f !== 23 || fall_f !== 33) begin
         $display("FAILED first output at %0d/%0d ps", rise_f, fall_f);
         failed = 1;
      end
      if (rise_s !== 29 || fall_s !== 39) begin
         $display("FAILED second output at %0d/%0d ps", rise_s, fall_s);
         failed = 1;
      end
      if (width_f !== 30 || width_s !== 30) begin
         $display("FAILED WIDTH notifiers at %0d/%0d ps", width_f, width_s);
         failed = 1;
      end
      if (!failed) $display("PASSED");
      $finish;
   end
endmodule
