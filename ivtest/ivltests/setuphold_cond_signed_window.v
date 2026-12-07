// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module qualified_ff(input C, D, EN, output reg Q);
  reg n;
  wire dc, dd;
  initial n = 0;
  always @(posedge dc) Q <= dd;
  specify
    $setuphold(posedge C &&& EN, posedge D, 0,0,n,,,dc,dd);
  endspecify
endmodule

module tb;
  reg c, d, en;
  wire qa, qb, qh;
  integer failures;
  qualified_ff recovered(c,d,en,qa), restored(c,d,en,qb), held(c,d,en,qh);
  time ta, tb_time, th;
  always @(posedge recovered.dd) ta = $time;
  always @(posedge restored.dd) tb_time = $time;
  always @(posedge held.dd) th = $time;
  initial begin
    failures=0;
    $sdf_annotate("ivltests/setuphold_cond_signed_window.sdf", tb);
    #1; c=0; d=0; en=1;
    #99 d=1; #1;
    // A named terminal already has D=1 pending at 105 ps. Changing HOLD
    // here would move that delivery, so the previous pair must survive.
    $sdf_annotate("ivltests/setuphold_cond_signed_pending.sdf", held);
    $shc_watch("tb.recovered","setuphold","C","posedge","D","posedge",3,3,0,0,"n",1'b0,1,102);
    $shc_watch("tb.restored","setuphold","C","posedge","D","posedge",25,25,-6,0,"n",1'b0,1,110);
    $shc_watch("tb.held","setuphold","C","posedge","D","posedge",20,20,-4,0,"n",1'b0,1,110);
    $shc_start;
    #1 c=1; #1;
    if ({qa,qb,qh} !== 3'b100) begin
      $display("FAILED: first sample %b%b%b", qa,qb,qh);
      failures=failures+1;
    end
    c=0; #7 c=1; #1;
    if (ta !== 100 || tb_time !== 107 || th !== 105 || {qa,qb,qh} !== 3'b111) begin
      $display("FAILED: data times %0d/%0d/%0d, second sample %b%b%b",ta,tb_time,th,qa,qb,qh);
      failures=failures+1;
    end
    if (!failures) $shc_finish;
    $finish(0);
  end
endmodule
