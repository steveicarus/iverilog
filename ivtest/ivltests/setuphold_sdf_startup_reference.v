// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module startup_reference_ff(clk, d, q);
   input clk, d;
   output reg q;
   wire dc, dd;
   reg nr, nf;
   time clock_time, clock_low_time, data_time;
   initial begin nr=0; nf=0; end
   always @(posedge dc) begin clock_time=$time; q<=dd; end
   always @(negedge dc) clock_low_time=$time;
   always @(negedge dd) data_time=$time;
   specify
      $setuphold(posedge clk, posedge d, 0,0, nr,,, dc,dd);
      $setuphold(posedge clk, negedge d, 0,0, nf,,, dc,dd);
   endspecify
endmodule

module tb;
   reg clk, d;
   wire qa, qb;
   reg failed;
   startup_reference_ff a(clk,d,qa), b(clk,d,qb);
`ifdef REJECT_UPDATES
   reg raw_clk, raw_d;
   no_delayed_clock legacy(raw_clk,raw_d);
   initial begin
      #1 raw_clk=0; raw_d=1;
      #99 raw_clk=1; #1 raw_d=0;
   end
`endif

   task fall_at;
      input integer offset;
      input [1:0] expected_q;
      time k;
      begin
         k=$time;
         clk=1;
         #offset d=0;
         #(350-offset);
         if (a.clock_time !== k+5 || b.clock_time !== k+9 ||
             a.data_time !== k+offset || b.data_time !== k+offset ||
             {qa,qb} !== expected_q) begin
            $display("FAILED at %0d: clock=%0d/%0d data=%0d/%0d Q=%b%b",
                     k,a.clock_time,b.clock_time,a.data_time,b.data_time,qa,qb);
            failed=1;
         end
         clk=0;
         #100 d=1;
         #550;
      end
   endtask

   initial begin
      failed=0;
      $sdf_annotate("ivltests/setuphold_sdf_startup_reference.sdf",tb);
`ifdef REJECT_UPDATES
      $sdf_annotate("ivltests/setuphold_sdf_startup_reference_reject.sdf",tb);
`endif
      #1 clk=0; d=1;
`ifdef REJECT_UPDATES
      // A delayed CLK transition has been scheduled. A new negative SETUP
      // must not move it or replace either field of the bound pair.
      #1 $sdf_annotate("ivltests/setuphold_sdf_startup_reference_late.sdf",tb);
      #1;
`else
      #2;
`endif
      // Check simulator diagnostics on the same stimulus without VPI trace output.
`ifndef CHECK_DIAGNOSTICS
      $shc_population("tb.a",2);
      $shc_watch("tb.a","setuphold","clk","posedge","d","posedge",
                 99,99,64,64,"nr",1'b0,1,12005);
      $shc_watch("tb.a","setuphold","clk","posedge","d","negedge",
                 -4,0,236,236,"nf",1'b0,2,5006,6008);
      $shc_population("tb.b",2);
      $shc_watch("tb.b","setuphold","clk","posedge","d","posedge",
                 109,109,60,60,"nr",1'b0,1,12009);
      $shc_watch("tb.b","setuphold","clk","posedge","d","negedge",
                 -8,0,254,254,"nf",1'b0,2,7240,8236);
`ifdef REJECT_UPDATES
      // With no named delayed clock, the zero-SETUP approximation must
      // retain a positive HOLD supplied in the same SDF entry.
      $shc_population("tb.legacy",1);
      $shc_watch("tb.legacy","setuphold","clk","posedge","d","negedge",
                 0,0,236,236,"n",1'b0,1,101);
`endif
      $shc_start;
`endif

      #8;
      if (a.clock_low_time !== 6 || b.clock_low_time !== 10) begin
         $display("FAILED: initial clock deliveries at %0d/%0d",a.clock_low_time,b.clock_low_time);
         failed=1;
      end
      #2989;
      // Falling-data windows are (K+4,K+236) and (K+8,K+254).
      // Between the two delivered clocks the two flops sample opposite bits.
      fall_at(2,   2'b00);
      fall_at(4,   2'b00);
      fall_at(6,   2'b10);
      fall_at(8,   2'b10);
      fall_at(240, 2'b11);
      fall_at(236, 2'b11);
      fall_at(254, 2'b11);
      fall_at(256, 2'b11);

      // Separate violation on each rising-data sibling, at its own clock.
      d=0; #990 d=1; #10 clk=1;
      #200;
`ifndef CHECK_DIAGNOSTICS
      if (!failed) $shc_finish;
`endif
      $finish(0);
   end
endmodule

`ifdef REJECT_UPDATES
module no_delayed_clock(clk,d);
   input clk,d;
   reg n;
   initial n=0;
   specify
      $setuphold(posedge clk, negedge d,0,0,n);
   endspecify
endmodule
`endif
