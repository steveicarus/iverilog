// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module timed_cell(input D, input CLK, input copy, output observed);
  assign observed = copy;
  reg n;
  initial n = 0;
  specify
    specparam T = 20;
    $setup(posedge D, posedge CLK, T, n);
  endspecify
endmodule

module parameterized_cell #(parameter BASE = 20) (input D, input CLK);
  reg n;
  initial n = 0;
  specify
    specparam T = BASE;
    $setup(posedge D, posedge CLK, T, n);
  endspecify
endmodule

module tb;
  reg D, CLK, failed;
  wire f, s, t;
  // A fixed specparam can also occur on a cell with tied inputs.
  timed_cell fast(D, CLK, CLK, f);
  timed_cell slow(D, CLK, CLK, s);
  timed_cell tied(D, CLK, D, t);
  parameterized_cell default_limit(D, CLK);
  parameterized_cell #(.BASE(4)) short_limit(D, CLK);

  initial begin
    failed = 0;
    D = 0;
    CLK = 0;
    #1;
    $sdf_annotate("ivltests/specparam_sdf_celltype.sdf", tb);
    $sh_watch("tb.fast", "setup", "CLK", "posedge", "D", "posedge", 6.0, 6, "n", 1'b0, 0);
    $sh_watch("tb.slow", "setup", "CLK", "posedge", "D", "posedge", 15.0, 15, "n", 1'b0, 1, 40);
    $sh_watch("tb.tied", "setup", "CLK", "posedge", "D", "posedge", 6.0, 6, "n", 1'b0, 0);
    $sh_watch("tb.default_limit", "setup", "CLK", "posedge", "D", "posedge", 20.0, 20, "n", 1'b0, 1, 40);
    $sh_watch("tb.short_limit", "setup", "CLK", "posedge", "D", "posedge", 4.0, 4, "n", 1'b0, 0);
    $sh_start;
    #29 D = 1;
    #1 if ({f, s, t} !== 3'b001) begin
      $display("FAILED: copy ports %b%b%b", f, s, t);
      failed = 1;
    end
    #9 CLK = 1;
    #1 if (!failed) $sh_finish;
    $finish;
  end
endmodule
