// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module timed_leaf #(parameter LATENCY = 3) (input a, output q);
  assign #(LATENCY) q = a;
endmodule

module inner(input a, output q);
  timed_leaf u(a, q);
endmodule

module wrapper(input a, output q);
  specify specparam T = 1; endspecify
  inner child(a, q);
endmodule

module tb;
  reg a;
  wire first_q, second_q;
  wrapper first(a, first_q), second(a, second_q);
  defparam second.child.u.LATENCY = 9;
  integer first_edges = 0, second_edges = 0, errors = 0;
  always @(posedge first_q) begin
    first_edges = first_edges + 1;
    if ($time != 23) begin $display("FAILED first rose at %0t", $time); errors = errors + 1; end
  end
  always @(posedge second_q) begin
    second_edges = second_edges + 1;
    if ($time != 29) begin $display("FAILED second rose at %0t", $time); errors = errors + 1; end
  end
  initial begin
    a = 0; #20 a = 1; #15;
    if (first_edges != 1 || second_edges != 1) begin
      $display("FAILED: first/second edges %0d/%0d", first_edges, second_edges);
      errors = errors + 1;
    end
    if (errors == 0) $display("PASSED");
  end
endmodule
