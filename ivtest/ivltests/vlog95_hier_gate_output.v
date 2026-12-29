// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ns/1ns

module delayed_gate(input a, output y);
   buf #2 (y, a);
endmodule

module tb;
   reg a, clk, q;
   wire [1:0] bus;
   delayed_gate dut(a, bus[0]);
   integer changes = 0, errors = 0;

   always @(bus[0]) if ($time >= 10) begin
      changes = changes + 1;
      if (!((changes == 1 && $time == 12 && bus[0] === 1'b1) ||
            (changes == 2 && $time == 22 && bus[0] === 1'b0))) begin
         $display("FAILED at %0d, bus[0]=%b", $time, bus[0]);
         errors = errors + 1;
      end
   end

   // Sample after the gate delay but before a second copy would expire.
   always @(posedge clk) q <= bus[0];

   initial begin
      a = 0;
      clk = 0;
      #10 a = 1;
      #3 clk = 1;
      #2 clk = 0;
      if (q !== 1'b1) begin
         $display("FAILED at %0d, q=%b", $time, q);
         errors = errors + 1;
      end
      #5 a = 0;
      #3 clk = 1;
      #2;
      if (q !== 1'b0) begin
         $display("FAILED at %0d, q=%b", $time, q);
         errors = errors + 1;
      end
      if (changes != 2) $display("FAILED, got %0d changes", changes);
      else if (errors == 0) $display("PASSED");
   end
endmodule
