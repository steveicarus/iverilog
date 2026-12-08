// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module gated_ff(input K, D, R, sh_stamp, sh_en, rr_stamp, rr_en, output reg q);
  wire dk, dd, dr, rk;
  reg sh, rr;
  initial begin sh = 0; rr = 0; end
  always @(posedge dk or negedge dr)
    if (!dr) q <= 0; else q <= dd;
  specify
    $setuphold(posedge K, posedge D, 10, 10, sh, sh_stamp, sh_en, dk, dd);
    $recrem(posedge R, posedge K, 10, 10, rr, rr_stamp, rr_en, dr, rk);
  endspecify
endmodule
module tb;
  reg k,d,r,ss,se,rs,re;
  wire q;
  integer seen;
  reg failed;
  gated_ff u(k,d,r,ss,se,rs,re,q);
  always @(posedge u.dr) begin
    if ($time != 95) begin
      $display("FAILED: dr arrived at %0t",$time); failed=1;
    end
    seen=seen+1;
  end
  always @(posedge u.dd) begin
    if ($time != 105) begin
      $display("FAILED: dd arrived at %0t",$time); failed=1;
    end
    seen=seen+1;
  end
  always @(posedge u.dk) begin
    if ($time != 100 && $time != 130) begin
      $display("FAILED: dk arrived at %0t",$time); failed=1;
    end
    seen=seen+1;
  end
  always @(posedge u.rk) begin
    if ($time != 100 && $time != 130) begin
      $display("FAILED: rk arrived at %0t",$time); failed=1;
    end
    seen=seen+1;
  end
  initial begin
    k=0; d=0; r=0; ss=1; se=0; rs=1; re=0; seen=0; failed=0;
    #1;
    $gate_watch("tb.u","setuphold","K","posedge","D","posedge",10,10,10,10,"sh",1'b0,1,105);
    $gate_watch("tb.u","recrem","R","posedge","K","posedge",10,10,10,10,"rr",1'b0,1,100);
    $gate_start;
    #94 r=1;
    #2 rs=0; re=1;
    #3 k=1;
    #1; if (q !== 0) begin
      $display("FAILED: Q before data = %b",q); failed=1;
    end
    ss=0; se=1; re=0;
    #4 d=1;
    #15 k=0;
    #10 k=1;
    #1;
    if (seen!=6 || q!==1 || {u.rr,u.sh}!==2'b11) begin
      $display("FAILED: deliveries=%0d Q=%b notifiers=%b%b",seen,q,u.rr,u.sh); failed=1;
    end
    if (!failed) $gate_finish;
    $finish(0);
  end
endmodule
