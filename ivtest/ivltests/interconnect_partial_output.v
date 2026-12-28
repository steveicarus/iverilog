// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ns/1ns

module driver(input a, output [3:0] y);
   assign #2 y[2] = a;
endmodule

module tb;
   reg a;
   wire [3:0] y;
   driver dut(a, y);
   integer changes = 0, errors = 0;

   always @(y) if ($time >= 5) begin
      changes = changes + 1;
      if (!((changes == 1 && $time == 7 && y === 4'bz1zz) ||
            (changes == 2 && $time == 12 && y === 4'bz0zz))) begin
         $display("FAILED at %0d, y=%b", $time, y);
         errors = errors + 1;
      end
   end

   initial begin
      a = 0;
      #5 a = 1;
      #5 a = 0;
      #5;
      if (changes != 2) $display("FAILED, got %0d changes", changes);
      else if (errors == 0) $display("PASSED");
   end
endmodule
