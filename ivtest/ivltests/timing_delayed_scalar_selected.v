// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps

// Each scalar delayed wire must follow just the named source bit.
module sample(input clk, input [1:0] d, input [3:4] a, output reg [2:0] q);
   wire dc, hi, lo, asc;
   reg notifier;
   specify
      $setuphold(posedge clk, d[1], 1, 1, notifier,,, dc, hi);
      $setuphold(posedge clk, d[0], 1, 1, notifier,,, dc, lo);
      $setuphold(posedge clk, a[4], 1, 1, notifier,,, dc, asc);
   endspecify
   always @(posedge dc) q <= {hi, lo, asc};
endmodule

module tb;
   reg clk, failed;
   reg [1:0] d;
   reg [3:4] a;
   wire [2:0] q;
   sample dut(clk, d, a, q);

   task capture;
      input [1:0] data;
      input [3:4] other;
      input [2:0] expected;
      begin
         d = data;
         a = other;
         #5 clk = 1;
         #1;
         if ({dut.hi, dut.lo, dut.asc} !== expected) begin
            $display("FAILED at %0t: delayed bits %b%b%b, expected %b",
                     $time, dut.hi, dut.lo, dut.asc, expected);
            failed = 1;
         end
         if (q !== expected) begin
            $display("FAILED at %0t: q=%b, expected %b", $time, q, expected);
            failed = 1;
         end
         #4 clk = 0;
      end
   endtask

   initial begin
      failed = 0;
      clk = 0;
      capture(2'b01, 2'b10, 3'b010);
      capture(2'b10, 2'b01, 3'b101);
      capture(2'bxz, 2'b0z, 3'bxzz);
      capture(2'bzx, 2'b1x, 3'bzxx);
      if (!failed) $display("PASSED");
   end
endmodule
