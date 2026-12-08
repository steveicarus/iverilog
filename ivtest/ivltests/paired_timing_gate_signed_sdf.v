// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module gated(input K,D,G,output reg Q);
  wire dk,dd;
  reg n;
  initial n=0;
  always @(posedge dk) Q <= dd;
  specify $setuphold(posedge K,posedge D,0,0,n,G,G,dk,dd); endspecify
endmodule
module plain(input K,D,output reg Q);
  wire dk,dd;
  reg n;
  initial n=0;
  always @(posedge dk) Q <= dd;
  specify $setuphold(posedge K,posedge D,0,0,n,,,dk,dd); endspecify
endmodule
module tb;
  reg k,d,g;
  wire gated_q,plain_q;
  gated a(k,d,g,gated_q);
  plain b(k,d,plain_q);
  integer a_count,b_count;
  reg failed;
  always @(posedge a.dd) begin
    if ($time != 200) begin
      $display("FAILED: gated dd at %0t",$time); failed=1;
    end
    a_count=a_count+1;
  end
  always @(posedge b.dd) begin
    if ($time != 261) begin
      $display("FAILED: plain dd at %0t",$time); failed=1;
    end
    b_count=b_count+1;
  end
  initial begin
    a_count=0; b_count=0; failed=0;
    $sdf_annotate("ivltests/paired_timing_gate_signed_sdf.sdf",tb);
    #1; k=0; d=0; g=1;
    $shc_watch("tb.a","setuphold","K","posedge","D","posedge",0,0,0,0,"n",1'b0,0);
    $shc_watch("tb.b","setuphold","K","posedge","D","posedge",120,120,-60,0,"n",1'b0,0);
    $shc_start;
    #199 d=1;
    #20 k=1;
    #1; if (gated_q !== 1 || plain_q !== 0) begin
      $display("FAILED: captured data"); failed=1;
    end
    #41; if (a_count!=1 || b_count!=1) begin
      $display("FAILED: missing terminal transition"); failed=1;
    end
    if (!failed) $shc_finish;
    $finish(0);
  end
endmodule
