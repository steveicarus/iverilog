// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module tb(input C, D);
  specify
    $setuphold(posedge C, posedge D, 50, -60);
  endspecify
endmodule
