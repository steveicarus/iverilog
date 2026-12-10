// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ns/10ps
module window_ff #(parameter S = -0.060, H = 0.050)(input C, D, output reg Q);
  reg n;
  wire dc, dd;
  initial n = 0;
  always @(posedge dc) Q <= dd;
  specify
    $setuphold(posedge C, posedge D, S, H, n,,, dc, dd);
  endspecify
endmodule

`timescale 1ps/1ps
module tb;
  reg c, d;
  wire qa, qb, qc;
  window_ff invalid(c, d, qa);
  window_ff #(-0.054, 0.050) equal_pair(c, d, qb);
  window_ff #(-0.044, 0.054) interior(c, d, qc);
  time ca, cb, cc;
  always @(posedge invalid.dc) ca = $time;
  always @(posedge equal_pair.dc) cb = $time;
  always @(posedge interior.dc) cc = $time;
  initial begin
    #1; c=0; d=0;
    $shc_watch("tb.invalid", "setuphold", "C","posedge","D","posedge",
               0,0,0.050,50,"n",1'b0,1,110);
    $shc_watch("tb.equal_pair", "setuphold", "C","posedge","D","posedge",
               0,0,0.050,50,"n",1'b0,1,110);
    $shc_watch("tb.interior", "setuphold", "C","posedge","D","posedge",
               -0.040,0,0.050,50,"n",1'b0,0);
    $shc_start;
    #99 c=1; #10 d=1; #40;
    if (ca !== 100 || cb !== 100 || cc !== 141 || {qa,qb,qc} !== 3'b001)
      $display("FAILED: reference times %0d/%0d/%0d Q=%b%b%b", ca,cb,cc,qa,qb,qc);
    else $shc_finish;
    $finish(0);
  end
endmodule
