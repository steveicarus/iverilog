// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module startup_initial_ff(clk, d, rst_n, q);
   input clk, d, rst_n;
   output reg q;
   wire dc, dd, dr;
   reg nr, nf, na;
   time clock_time, falling_data, rising_data;
   initial begin nr=0; nf=0; na=0; end
   always @(posedge dc or negedge dr) if (!dr) q<=0; else q<=dd;
   always @(posedge dc) clock_time=$time;
   always @(negedge dd) falling_data=$time;
   always @(posedge dd) rising_data=$time;
   specify
      $setuphold(posedge clk,posedge d,261,-43,nr,,,dc,dd);
      $setuphold(posedge clk,negedge d,205,45,nf,,,dc,dd);
      $recrem(posedge rst_n,posedge clk,0,0,na,,,dr,dc);
   endspecify
endmodule

module tb;
   reg c,d,a,failed;
   wire q;
   startup_initial_ff u(c,d,a,q);
   initial begin
      failed=0;
      // Static HOLD has queued the first X on dd at 44 ps. Annotating
      // RECOVERY moves data to +46 ps. Clearing negative HOLD would put
      // future data at +2 ps, ahead of that X, and must be rejected.
      $sdf_annotate("ivltests/recrem_sdf_startup_signed_initial.sdf",tb);
      $rrc_population("tb.u",3);
      $rrc_watch("tb.u","setuphold","clk","posedge","d","posedge",
                 261,261,-43,0,"nr",1'b0,1,49);
      $rrc_watch("tb.u","setuphold","clk","posedge","d","negedge",
                 205,205,45,45,"nf",1'b0,1,49);
      $rrc_watch("tb.u","recrem","rst_n","posedge","clk","posedge",
                 -1,0,176,176,"na",1'b0,0);
      $rrc_start;
      c=0; d=0; a=0;
      #1 d=1; a=1;
      #40;
      if (u.dd !== 1'bz) begin $display("FAILED early data %b",u.dd); failed=1; end
      #4;
      if (u.dd !== 1'bx) begin $display("FAILED missing initial X %b",u.dd); failed=1; end
      #2 c=1;
      #4;
      if (u.falling_data !== 46 || u.rising_data !== 47 ||
          u.clock_time !== 49 || q !== 1) begin
         $display("FAILED data %0d/%0d clock %0d Q %b",
                  u.falling_data,u.rising_data,u.clock_time,q);
         failed=1;
      end
      if (!failed) $rrc_finish;
      $finish(0);
   end
endmodule
