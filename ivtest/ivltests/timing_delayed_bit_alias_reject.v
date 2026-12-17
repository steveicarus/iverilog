// Copyright (c) 2026 Stephen Williams (steve@icarus.com)
// SPDX-License-Identifier: GPL-2.0-or-later
// A bit-select delayed terminal takes a scalar source or one bit of a data
// vector, and must be a bit of a net. These are rejected the same way with
// and without specify timing.
`timescale 1ps/1ps

module tb;
  reg k;
  wire [1:0] d, r;
`ifdef VARIABLE_TERMINAL
  reg [1:0] dd;
`else
  wire [1:0] dd;
`endif
  wire dk;
  specify
`ifdef VECTOR_SOURCE
    $setuphold(posedge k, d, 1, 1, , , , dk, dd[0]);
`elsif SELECTED_REFERENCE
    $recrem(negedge r[0], posedge k, 1, 1, , , , dd[1], dk);
`else
    $setuphold(posedge k, d[0], 1, 1, , , , dk, dd[0]);
`endif
  endspecify
endmodule
