// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module sh_cell(input D, B, C);
  specify
    $setup(posedge D, posedge C, 19);
    $hold(posedge C, posedge D, 3);
    $setuphold(posedge C, posedge D, 19, 3);
    // B has no standalone check to restrict its negative HOLD.
    $setuphold(posedge C, posedge B, 19, 3);
  endspecify
endmodule

module tb;
  reg D, B, C;
  sh_cell u(D, B, C);
  initial $sdf_annotate("ivltests/setuphold_sdf_info.sdf", tb);
endmodule
