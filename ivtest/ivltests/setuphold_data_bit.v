// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module checked_bits(input C, input [1:0] BL, output [1:0] delayed, output reg Q);
  reg n0, n1;
  wire clock_copy;
  initial begin n0 = 0; n1 = 0; end
  always @(posedge clock_copy) Q <= delayed[0];
  specify
    $setuphold(posedge C, BL[0], 2, 2, n0,,,clock_copy,delayed[0]);
    $setuphold(posedge C, BL[1], 2, 2, n1,,,clock_copy,delayed[1]);
  endspecify
endmodule

module checked_scalar(input C, D, output delayed, output reg Q);
  reg n;
  wire clock_copy;
  initial n = 0;
  always @(posedge clock_copy) Q <= delayed;
  specify
    $setuphold(posedge C, D, 12, 8, n,,,clock_copy,delayed);
  endspecify
endmodule

module top;
  reg clk, scalar;
  reg [1:0] bits;
  wire [1:0] delayed;
  wire scalar_delayed, q, scalar_q;
  integer failures;
  time bit_at, peer_at, scalar_at;
  checked_bits target(clk, bits, delayed, q);
  checked_scalar control(clk, scalar, scalar_delayed, scalar_q);
  always @(delayed[0]) bit_at = $time;
  always @(delayed[1]) peer_at = $time;
  always @(scalar_delayed) scalar_at = $time;

  task observe;
    input expected_q;
    input time data_time, peer_time;
    begin
      if (delayed !== bits || scalar_delayed !== scalar) begin
        $display("FAILED delayed terminals at %0t: %b/%b", $time, delayed, scalar_delayed);
        failures = failures + 1;
      end
      if (bit_at !== data_time || scalar_at !== data_time || peer_at !== peer_time) begin
        $display("FAILED terminal arrival at %0t: %0d/%0d peer %0d", $time, bit_at, scalar_at, peer_at);
        failures = failures + 1;
      end
      if (q !== expected_q || scalar_q !== expected_q) begin
        $display("FAILED sampled Q at %0t: %b/%b", $time, q, scalar_q);
        failures = failures + 1;
      end
    end
  endtask

  initial begin
    failures = 0;
    clk = 0; bits = 0; scalar = 0;
    #1;
    $sdf_annotate("ivltests/setuphold_data_bit.sdf", target);
    $shc_population("top.target", 2);
    $shc_population("top.control", 1);
    $shc_watch("top.target", "setuphold", "C", "posedge", "BL[0]", "any",
               12, 12, 8, 8, "n0", 1'b0, 2, 100, 205);
    $shc_watch("top.target", "setuphold", "C", "posedge", "BL[1]", "any",
               2, 2, 2, 2, "n1", 1'b0, 1, 301);
    $shc_watch("top.control", "setuphold", "C", "posedge", "D", "any",
               12, 12, 8, 8, "n", 1'b0, 2, 100, 205);
    $shc_start;
    #94 bits[0] = 1; scalar = 1;
    #5 clk = 1;
    #1 observe(1, 95, 0);
    #19 clk = 0;
    #80 clk = 1;
    #5 bits[0] = 0; scalar = 0;
    #1 observe(1, 205, 0);
    #14 clk = 0;
    #75 bits[1] = 1;
    #5 clk = 1;
    #1 bits[1] = 0;
    #1 observe(0, 205, 301);
    if (failures == 0) $shc_finish;
    $finish(0);
  end
endmodule
