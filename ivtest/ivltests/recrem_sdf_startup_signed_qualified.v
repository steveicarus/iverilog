// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module qualified_ff(input clk, d, setn, use_delayed, output reg q);
   wire dc, dd, da;
   wire enabled = use_delayed ? da : setn;
   reg nr, nf, na;
   time last_release;

   initial begin nr=0; nf=0; na=0; end
   always @(posedge dc or negedge da)
     if (!da) q <= 1'b1;
     else q <= dd;
   always @(posedge da) last_release = $time;

   specify
      $setuphold(posedge clk, posedge d, 273, 26, nr,,, dc, dd);
      $setuphold(posedge clk &&& (enabled === 1'b1),
                 negedge d &&& (enabled === 1'b1), 224, 26, nf,,, dc, dd);
      $recrem(posedge setn, posedge clk, 0, 0, na,,, da, dc);
   endspecify
endmodule

module tb;
   reg clk, d, setn, failed;
   wire qr, qd;
   qualified_ff raw_gate(clk, d, setn, 1'b0, qr);
   qualified_ff delayed_gate(clk, d, setn, 1'b1, qd);

   initial begin
      failed = 0;
      $sdf_annotate("ivltests/recrem_sdf_startup_signed_qualified.sdf", tb);
      $rrc_watch("tb.raw_gate","recrem","setn","posedge","clk","posedge",
                 511,511,-70,0,"na",1'b0,0);
      $rrc_watch("tb.delayed_gate","recrem","setn","posedge","clk","posedge",
                 511,511,-70,0,"na",1'b0,0);
      // The pin has risen by the clock edge. The delayed copy is still low.
      $rrc_watch("tb.raw_gate","setuphold","clk","posedge","d","negedge",
                 224,224,26,26,"nf",1'b0,1,10000);
      $rrc_watch("tb.delayed_gate","setuphold","clk","posedge","d","negedge",
                 224,224,26,26,"nf",1'b0,0);
      $rrc_watch("tb.raw_gate","setuphold","clk","posedge","d","posedge",
                 273,273,26,26,"nr",1'b0,0);
      $rrc_watch("tb.delayed_gate","setuphold","clk","posedge","d","posedge",
                 273,273,26,26,"nr",1'b0,0);
      $rrc_start;
      #100 d = 1;
      #100 clk = 0;
      #300 setn = 0;
      #9430 setn = 1; // 9930 ps at the pin, 10001 ps at the delayed terminal.
      #30 d = 0;
      #40 clk = 1;
      #2;
      if (raw_gate.last_release !== 10001 || delayed_gate.last_release !== 10001) begin
         $display("FAILED releases %0d/%0d", raw_gate.last_release, delayed_gate.last_release);
         failed = 1;
      end
      if (qr !== 1'b1 || qd !== 1'b1) begin
         $display("FAILED Q %b/%b", qr, qd);
         failed = 1;
      end
      if (!failed) $rrc_finish;
      $finish(0);
   end
endmodule
