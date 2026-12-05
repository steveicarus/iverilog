// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module window_check #(parameter S = 50, H = -60)(input C, D, output data_copy);
  reg n;
  wire dc, dd;
  initial n = 0;
  assign data_copy = dd;
  specify
    $setuphold(posedge C, posedge D, S, H, n,,, dc, dd);
  endspecify
endmodule

module tb;
  reg c, d;
  wire d1, d2;
  window_check reversed(c,d,d1);
  window_check #(50,-50) equal_limits(c,d,d2);
  initial begin
    c=0; d=0;
    #1;
    $shc_watch("tb.reversed", "setuphold", "C","posedge","D","posedge", 50,50,0,0,"n",1'b0,0);
    $shc_watch("tb.equal_limits", "setuphold", "C","posedge","D","posedge", 50,50,0,0,"n",1'b0,0);
    $shc_start;
    #1 d=1;
    #1;
    if ({d1,d2} !== 2'b11) $display("FAILED: data still shifted");
    $shc_finish;
    $finish(0);
  end
endmodule
