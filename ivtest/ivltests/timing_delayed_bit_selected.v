// Copyright (c) 2026 Stephen Williams (steve@icarus.com)
// SPDX-License-Identifier: GPL-2.0-or-later
// A constant bit-select delayed terminal fed from a bit-select source must
// drive only its own bit, also when specify timing is disabled. The other
// bit of the delayed vector has no driver and must stay z.
`timescale 1ns/1ps

module sram(input [1:0] TADR, input [2:1] TDIN, input CLK);
  wire [1:0] delayed_TADR;
  wire [2:1] delayed_TDIN;
  reg notifier;
  specify
    $setuphold(posedge CLK, TADR[0], 1, 1, notifier, , , , delayed_TADR[0]);
    $setuphold(posedge CLK, TDIN[2], 1, 1, notifier, , , , delayed_TDIN[2]);
  endspecify
endmodule

module tb;
  reg clk;
  reg [1:0] tadr;
  reg [2:1] tdin;
  reg failed;

  sram dut(tadr, tdin, clk);

  task check(input [1:0] expected_tadr, input [2:1] expected_tdin);
    begin
      if (dut.delayed_TADR !== expected_tadr || dut.delayed_TDIN !== expected_tdin) begin
        $display("FAILED delayed_TADR=%b delayed_TDIN=%b at %0t",
                 dut.delayed_TADR, dut.delayed_TDIN, $time);
        failed = 1;
      end
    end
  endtask

  initial begin
    failed = 0;
    clk = 0; tadr = 2'b01; tdin = 2'b10;
    #10 check(2'bz1, 2'b1z);
    tadr = 2'b10; tdin = 2'b01;
    #10 check(2'bz0, 2'b0z);
    clk = 1;
    #10 check(2'bz0, 2'b0z);
    clk = 0; tadr = 2'b11; tdin = 2'b11;
    #10 check(2'bz1, 2'b1z);
    if (!failed) $display("PASSED");
    $finish(0);
  end
endmodule
