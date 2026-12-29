// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ns/1ns

module delayed_or(input a, b);
   wire tap;
   or #2 (tap, a, b);
endmodule

module wrapper(input a, b);
   delayed_or u(a, b);
endmodule

module tb;
   reg a, b;
   wrapper dut(a, b);
   integer changes = 0, errors = 0;

   // Watch the delivered value, even when the driver is two levels down.
   always @(dut.u.tap) if ($time >= 5) begin
      changes = changes + 1;
      if (!((changes == 1 && $time == 7 && dut.u.tap === 1'b1) ||
            (changes == 2 && $time == 12 && dut.u.tap === 1'b0))) begin
         $display("FAILED at %0d, tap=%b", $time, dut.u.tap);
         errors = errors + 1;
      end
   end

   initial begin
      a = 0;
      b = 0;
      #5 a = 1;
      #5 a = 0;
      #5;
      if (changes != 2) $display("FAILED, got %0d changes", changes);
      else if (errors == 0) $display("PASSED");
   end
endmodule
