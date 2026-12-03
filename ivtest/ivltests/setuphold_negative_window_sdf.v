// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module cell_ff(input C, D);
  wire dc, dd;
  reg n;
  initial n = 0;
  specify
    $setuphold(posedge C, posedge D, 1, 1, n,,, dc, dd);
  endspecify
endmodule
module tb;
  reg c, d;
  cell_ff full(c,d), partial_setup(c,d), partial_hold(c,d), valid(c,d);
  cell_ff equal_limits(c,d), zero_limits(c,d);
  initial begin
    $sdf_annotate("ivltests/setuphold_negative_window_sdf.sdf", tb);
    #1;
    $shc_watch("tb.full", "setuphold", "C","posedge","D","posedge", 50,50,0,0,"n",1'b0,0);
    $shc_watch("tb.partial_setup", "setuphold", "C","posedge","D","posedge", 50,50,0,0,"n",1'b0,0);
    $shc_watch("tb.partial_hold", "setuphold", "C","posedge","D","posedge", 70,70,0,0,"n",1'b0,0);
    $shc_watch("tb.valid", "setuphold", "C","posedge","D","posedge", 130,130,0,0,"n",1'b0,0);
    $shc_watch("tb.equal_limits", "setuphold", "C","posedge","D","posedge", 50,50,0,0,"n",1'b0,0);
    $shc_watch("tb.zero_limits", "setuphold", "C","posedge","D","posedge", 0,0,0,0,"n",1'b0,0);
    $shc_start;
    #1 $shc_finish;
    $finish(0);
  end
endmodule
