// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module ff(input clk, d, release_n, output reg q);
   parameter REC = -60, REM = 50;
   wire dc, dd, dr;
   reg nr, nf, na;
   initial begin nr=0; nf=0; na=0; end
   always @(posedge dc or negedge dr)
      if (!dr) q <= 0; else q <= dd;
   specify
      $setuphold(posedge clk, posedge d, 10, 10, nr,,, dc, dd);
      $setuphold(posedge clk, negedge d, 10, 10, nf,,, dc, dd);
      $recrem(posedge release_n, posedge clk, REC, REM, na,,, dr, dc);
   endspecify
endmodule

module tb;
   reg clk, late_release, early_release;
   wire qa, qb, qc;
   ff a(clk, 1'b1, late_release, qa);
   ff #(50,-60) b(clk, 1'b1, early_release, qb);
   ff #(-1.0e20,65) c(clk, 1'b1, late_release, qc);
   initial begin
      clk=0; late_release=0; early_release=0;
      #1;
      $rrc_watch("tb.a","setuphold","clk","posedge","d","posedge",
                 10,10,10,10,"nr",1'b0,0);
      $rrc_watch("tb.a","setuphold","clk","posedge","d","negedge",
                 10,10,10,10,"nf",1'b0,0);
      $rrc_watch("tb.b","setuphold","clk","posedge","d","posedge",
                 10,10,10,10,"nr",1'b0,0);
      $rrc_watch("tb.b","setuphold","clk","posedge","d","negedge",
                 10,10,10,10,"nf",1'b0,0);
      $rrc_watch("tb.c","setuphold","clk","posedge","d","posedge",
                 10,10,10,10,"nr",1'b0,0);
      $rrc_watch("tb.c","setuphold","clk","posedge","d","negedge",
                 10,10,10,10,"nf",1'b0,0);
      $rrc_watch("tb.a","recrem","release_n","posedge","clk","posedge",
                 0,0,50,50,"na",1'b0,1,110);
      $rrc_watch("tb.b","recrem","release_n","posedge","clk","posedge",
                 50,50,0,0,"na",1'b0,1,100);
      $rrc_watch("tb.c","recrem","release_n","posedge","clk","posedge",
                 0,0,65,65,"na",1'b0,1,110);
      $rrc_start;
      #94 early_release=1;
      #5 clk=1;
      #10 late_release=1;
      #1;
      if ({qa,qb,qc} !== 3'b010) begin
         $display("FAILED at %0t: Q=%b%b%b", $time, qa, qb, qc);
         $finish;
      end
      $rrc_finish;
      $finish(0);
   end
endmodule
