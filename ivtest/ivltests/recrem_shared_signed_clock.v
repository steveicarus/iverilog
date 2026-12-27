// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module reset_ff(clk, d, rst_n, q);
`ifndef STARTUP_RR
   parameter SR=261, HR=-43, SF=205, HF=45, REC=-1, REM=176;
`endif
   input clk, d, rst_n;
   output reg q;
   wire dc, dd, dr;
   reg nr, nf, na;
   time clock_time, data_time, release_time;
`ifdef STARTUP_RR
   time initial_clock_low, initial_reset;
   always @(negedge dc) initial_clock_low=$time;
   always @(negedge dr) initial_reset=$time;
`endif
   initial begin nr=0; nf=0; na=0; end
   always @(posedge dc or negedge dr)
     if (!dr) q <= 0; else q <= dd;
   always @(posedge dc) clock_time=$time;
   always @(dd) data_time=$time;
   always @(posedge dr) release_time=$time;
   specify
`ifdef STARTUP_RR
      $setuphold(posedge clk, posedge d, 0, 0, nr,,, dc, dd);
      $setuphold(posedge clk, negedge d, 0, 0, nf,,, dc, dd);
      $recrem(posedge rst_n, posedge clk, 0, 0, na,,, dr, dc);
`else
      $setuphold(posedge clk, posedge d, SR, HR, nr,,, dc, dd);
      $setuphold(posedge clk, negedge d, SF, HF, nf,,, dc, dd);
      $recrem(posedge rst_n, posedge clk, REC, REM, na,,, dr, dc);
`endif
   endspecify
endmodule

module tb;
   reg clk, d, a, b;
   wire qa, qb;
   reset_ff p(clk,d,a,qa);
`ifdef STARTUP_RR
   reset_ff n(clk,d,b,qb);
`else
   reset_ff #(408,-133,580,-244,391,-47) n(clk,d,b,qb);
`endif

   reg failed;
   task sample;
      input [1:0] bits;
      input time c1, c2, d1, d2, a1, a2;
      begin
         if ({qa,qb} !== bits || p.clock_time !== c1 || n.clock_time !== c2 ||
             p.data_time !== d1 || n.data_time !== d2 ||
             p.release_time !== a1 || n.release_time !== a2) begin
            $display("FAILED at %0d: Q=%b%b CLK=%0d/%0d D=%0d/%0d release=%0d/%0d",
                     $time, qa,qb, p.clock_time,n.clock_time, p.data_time,n.data_time,
                     p.release_time,n.release_time);
            failed = 1;
         end
      end
   endtask

   initial begin
`ifdef STARTUP_RR
`ifdef SINGLE_RR
      $sdf_annotate("ivltests/recrem_sdf_startup_signed_single.sdf",tb);
`else
      $sdf_annotate("ivltests/recrem_sdf_startup_signed.sdf",tb);
`endif
`ifdef REJECT_RR
      $sdf_annotate("ivltests/recrem_sdf_startup_signed_reject.sdf",tb);
`endif
`endif
      clk=0; d=1; a=0; b=0;
      #3000 clk=1; #200 clk=0;
      #800 clk=1; #200 clk=0;
      #1800 clk=1; #400 clk=0;
      #600 clk=1;
   end
   initial begin
      #5990 d=0; #820 d=1;
   end
   initial begin
      #3001 a=1; #499 a=0; #503 a=1;
   end
   initial begin
      #2953 b=1; #547 b=0; #451 b=1;
   end

   initial begin
      failed=0;
      #1;
`ifdef REJECT_RR
      // The initial named CLK, D and async deliveries are still in flight.
      $sdf_annotate("ivltests/recrem_sdf_startup_signed_late.sdf",tb);
`endif
      $rrc_population("tb.p",3);
      $rrc_population("tb.n",3);
      $rrc_watch("tb.p","setuphold","clk","posedge","d","posedge",
                 261,261,-43,0,"nr",1'b0,1,7002);
      $rrc_watch("tb.p","setuphold","clk","posedge","d","negedge",
                 205,205,45,45,"nf",1'b0,1,6036);
      $rrc_watch("tb.p","recrem","rst_n","posedge","clk","posedge",
                 -1,0,176,176,"na",1'b0,1,4003);
      $rrc_watch("tb.n","setuphold","clk","posedge","d","posedge",
                 408,408,-133,0,"nr",1'b0,1,7055);
      $rrc_watch("tb.n","setuphold","clk","posedge","d","negedge",
                 580,580,-244,0,"nf",1'b0,0);
      $rrc_watch("tb.n","recrem","rst_n","posedge","clk","posedge",
                 391,391,-47,0,"na",1'b0,1,4000);
      $rrc_start;
`ifdef STARTUP_RR
      // A refused replacement at 1 ps must leave each initial delivery intact.
      #249;
      if (p.initial_clock_low!==2 || n.initial_clock_low!==0 ||
          p.initial_reset!==0 || n.initial_reset!==48 ||
          p.data_time!==46 || n.data_time!==245) begin
          $display("FAILED: initial CLK %0d/%0d reset %0d/%0d data %0d/%0d",
                   p.initial_clock_low,n.initial_clock_low,p.initial_reset,n.initial_reset,
                   p.data_time,n.data_time);
          failed = 1;
      end
      #2851;
`else
      #3100;
`endif
      // At the raw RR endpoints, release is delivered at 3001 ps in both
      // cells: just before the first delayed clock and after the second.
      sample(2'b10, 3002,3000, 46,245, 3001,3001);
      // Move the releases 2 ps into the windows; both checks must notify.
      #1000 sample(2'b01, 4002,4000, 46,245, 4003,3999);
      // Raw D fell before the clock, but both flops sampled the old D.
      #2200 sample(2'b11, 6002,6000, 6036,6235, 4003,3999);
      // The next data rise arrives before clock in p and after clock in n.
      #800 sample(2'b10, 7002,7000, 6856,7055, 4003,3999);
      if (!failed) $rrc_finish;
      $finish(0);
   end
endmodule
