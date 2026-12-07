// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module write_ff(clk,d,a,q);
 input clk,d,a;
 output reg q;
 reg nr,nf,na;
 wire dc,dd,da;
 initial begin nr=0; nf=0; na=0; end
 always @(posedge dc or negedge da)
    if (!da) q<=0; else q<=dd;
 specify
   $setuphold(posedge clk,posedge d,261,-43,nr,,,dc,dd);
   $setuphold(posedge clk,negedge d,205,45,nf,,,dc,dd);
   $recrem(posedge a,posedge clk,-1,176,na,,,da,dc);
 endspecify
endmodule
module tb;
 reg clk,d,a;
 wire q;
 write_ff u(clk,d,a,q);
 initial begin
    $sdf_annotate("ivltests/recrem_shared_signed_writes.sdf",tb);
    clk=0; d=0; a=0;
    #1 $sdf_annotate("ivltests/recrem_shared_signed_writes_late.sdf",tb);
    $rrc_population("tb.u",3);
    $rrc_watch("tb.u","setuphold","clk","posedge","d","posedge",
               261,261,-40,0,"nr",1'b0,1,1004);
    $rrc_watch("tb.u","setuphold","clk","posedge","d","negedge",
               198,198,55,55,"nf",1'b0,0);
    $rrc_watch("tb.u","recrem","a","posedge","clk","posedge",
               -1,0,176,176,"na",1'b0,0);
    $rrc_start;
    #99 a=1;
    #858 d=1;
    #42 clk=1;
    #3 if (u.dc!==1 || u.dd!==0 || q!==0) begin $display("FAILED: pre-data sample"); $finish; end
    #2 if (u.dd!==1 || q!==0) begin $display("FAILED: post-data sample"); $finish; end
    $rrc_finish;
    $finish;
 end
endmodule
