// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps

// A pulled input can also be the source of a delayed wire.
module sample(input tri1 clk, input wire data, output reg q);
   wire dclk, ddata, rclk, rdata;
   reg notifier;
   specify
      $setuphold(posedge clk, posedge data, 8, 3, notifier,,, dclk, ddata);
      $recrem(posedge data, posedge clk, 8, 3, notifier,,, rdata, rclk);
   endspecify
   always @(posedge dclk) q <= ddata;
endmodule

module test;
   reg clk, data, failed;
   wire q;
   sample dut(clk, data, q);

   task check;
      input expected;
      begin
         if (q !== expected) begin
            $display("FAILED: at %0t q=%b expected %b", $time, q, expected);
            failed = 1;
         end
         if ({dut.dclk, dut.ddata, dut.rclk, dut.rdata} !==
             {clk, data, clk, data}) begin
            $display("FAILED: at %0t delayed terminals %b%b %b%b expected %b%b",
                     $time, dut.dclk, dut.ddata, dut.rclk, dut.rdata, clk, data);
            failed = 1;
         end
      end
   endtask

   initial begin
      failed = 0;
      data = 0;
      clk = 0;
      #95 data = 1;
      #5 clk = 1;
      #1 check(1);
      #20 clk = 0;
      #29 data = 0;
      #30 clk = 1;
      #1 check(0);
      #10 clk = 0;
      #1 data = 1'bz;
      #1 clk = 1;
      #1 check(1'bz);
      #1 clk = 0;
      #1 data = 1'bx;
      #1 clk = 1;
      #1 check(1'bx);
      if (!failed) $display("PASSED");
   end
endmodule
