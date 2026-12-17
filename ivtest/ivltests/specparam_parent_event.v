// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps

// The specify limit is fixed, but the upward event is instance-specific.
module listener(input a, output reg seen);
   initial seen = 0;
   always @(posedge region.observed) seen = 1;
   specify
      specparam T = 1;
      $width(posedge a, T);
   endspecify
endmodule

module region #(parameter OFFSET = 0)(input a, output seen);
   reg observed;
   always @(a) observed <= #(2 + OFFSET) a;
   listener m(a, seen);
endmodule

module tb;
   reg a, failed;
   wire l, r;
   region left(a, l);
   region #(10) right(a, r);
   initial begin
      failed = 0;
      a = 0;
      #20 a = 1;
      #3;
      if ({l, r} !== 2'b10) begin
         $display("FAILED at 23 ps: %b%b", l, r);
         failed = 1;
      end
      #10;
      if ({l, r} !== 2'b11) begin
         $display("FAILED at 33 ps: %b%b", l, r);
         failed = 1;
      end
      if (!failed) $display("PASSED");
      $finish;
   end
endmodule
