// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module tb;
  reg clk = 0;
  reg notifier = 0;
  specify
    $period(posedge clk, 10, notifier);
  endspecify

  // Both violations occur after the low 32 bits of simulation time wrap.
  period_history_check #(2, 64'h1_0000_0009, 64'h1_0000_0012) check_late(notifier);
  initial begin
    #(64'h1_0000_0000) clk = 1;
    repeat (2) begin
      #1 clk = 0;
      #8 clk = 1;
    end
    #1 check_late.complete;
    $display("PASSED");
    $finish;
  end
endmodule
`include "period_history_check.vh"
