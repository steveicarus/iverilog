// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module rr_cell(input R, C);
  specify
    $recovery(posedge R, posedge C, 9);
    $removal(posedge R, posedge C, 11);
    $recrem(posedge R, posedge C, 19, 3);
  endspecify
endmodule

module tb;
  reg R, C;
  rr_cell u(R, C);

  // Each RECREM entry can update up to three checks in u.
  initial $sdf_annotate("ivltests/recrem_sdf_info.sdf", tb);
endmodule
