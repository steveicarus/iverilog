// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps

// The delayed wire sorts before its source register in the translated module.
module sample(input data, output reg q);
   reg raw_clk, notifier;
   wire dc, dd;
   integer rises;
   time last_rise;
   specify
      $setuphold(posedge raw_clk, data, 1, 1, notifier,,, dc, dd);
   endspecify
   always @(posedge dc) begin
      rises = rises + 1;
      last_rise = $time;
      q <= dd;
   end
   initial begin
      rises = 0;
      raw_clk = 0;
      #5 raw_clk = 1;
      #5 raw_clk = 0;
      #5 raw_clk = 1;
   end
endmodule

module tb;
   reg data, failed;
   wire q;
   sample dut(data, q);

   task check;
      input level;
      input integer count;
      input time stamp;
      input expected;
      begin
         if (dut.dc !== level) begin
            $display("FAILED at %0t: dc=%b, expected %b", $time, dut.dc, level);
            failed = 1;
         end
         if (dut.rises !== count || dut.last_rise !== stamp) begin
            $display("FAILED at %0t: %0d rises, last at %0t",
                     $time, dut.rises, dut.last_rise);
            failed = 1;
         end
         if (q !== expected) begin
            $display("FAILED at %0t: q=%b, expected %b", $time, q, expected);
            failed = 1;
         end
      end
   endtask

   initial begin
      failed = 0;
      data = 0;
      #6 check(1, 1, 5, 0);
      #5 check(0, 1, 5, 0);
      data = 1;
      #5 check(1, 2, 15, 1);
      if (!failed) $display("PASSED");
   end
endmodule
