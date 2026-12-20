// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module pulse_ff(input clk, d, setn, enabled, output reg q);
   wire dc, dd, da;
   reg sr, sf, rr, cw, cp, aw;
   reg self_period;
   integer nself;
   time t_self;
   integer nwidth, nperiod, nasync, nsh, nrr, nrise;
   time t_width, t_period, t_async, t_sh, t_rr, t_release;

   initial begin
      nwidth=0; nperiod=0; nasync=0; nsh=0; nrr=0; nrise=0;
      sr=0; sf=0; rr=0; cw=0; cp=0; aw=0; self_period=0; nself=0;
   end
   always @(posedge dc or negedge da)
     if (!da) q <= 1'b1;
     else q <= dd;
   always @(posedge da) t_release=$time;
   always @(cw) if ($time) begin nwidth=nwidth+1; t_width=$time; end
   always @(cp) if ($time) begin nperiod=nperiod+1; t_period=$time; end
   always @(self_period) if ($time) begin nself=nself+1; t_self=$time; end
   always @(aw) if ($time) begin nasync=nasync+1; t_async=$time; end
   always @(sf) if ($time) begin nsh=nsh+1; t_sh=$time; end
   always @(sr) if ($time) nrise=nrise+1;
   always @(rr) if ($time) begin nrr=nrr+1; t_rr=$time; end

   specify
      $setuphold(posedge clk &&& (setn === 1'b1), posedge d, 273, 26, sr,,, dc, dd);
      $setuphold(posedge clk &&& (setn === 1'b1), negedge d, 224, 26, sf,,, dc, dd);
      $recrem(posedge setn, posedge clk, 0, 0, rr,,, da, dc);
      $width(posedge clk, 30, 0, cw);
      $period(posedge clk, 50, cp);
      $period(posedge clk &&& (dc === 1'b1), 50, self_period);
      $width(negedge setn &&& (enabled === 1'b1), 30, 0, aw);
   endspecify
endmodule

module tb;
   reg clk, d, setn, enabled;
   wire qr, qc, qz;
   pulse_ff ff_removal(clk, d, setn, enabled, qr);
   pulse_ff ff_recovery(clk, d, setn, enabled, qc);
   pulse_ff ff_restored(clk, d, setn, enabled, qz);
   integer errors;

   initial begin
      errors=0;
      $sdf_annotate("ivltests/recrem_sdf_startup_signed_pulses.sdf",tb);
      #50 enabled=0;
      #50 d=1;
      #100 clk=0;
      #300 setn=0;
      #9430 setn=1;
      #30 d=0;
      #40 clk=1;                                   // 10000
      #42;
      if (ff_removal.t_release !== 10001 || ff_recovery.t_release !== 9930 ||
          qr !== 1'b1 || qc !== 1'b0) begin
         $display("FAILED delayed release or Q at first clock"); errors=errors+1;
      end
      #58 clk=0;
      #4900 clk=1; #12 clk=0; #18 clk=1; #100 clk=0;
      #4870 setn=0; #20 setn=1; #20 enabled=1;     // enable after raw close
      #1960 clk=1; #30 clk=0; #20 clk=1; #100 clk=0;
      #850 setn=0; #30 setn=1;                     // width at its limit
      #5970 setn=0; #800 setn=1; #200 clk=1;
      #100;
      if (ff_removal.nwidth !== 1 || ff_removal.t_width !== 15012 ||
          ff_recovery.nwidth !== 1 || ff_recovery.t_width !== 15053) begin
         $display("FAILED clock WIDTH count=%0d/%0d at %0d/%0d",
                  ff_removal.nwidth, ff_recovery.nwidth, ff_removal.t_width, ff_recovery.t_width);
         errors=errors+1;
      end
      if (ff_removal.nperiod !== 1 || ff_removal.t_period !== 15030 ||
          ff_recovery.nperiod !== 1 || ff_recovery.t_period !== 15071) begin
         $display("FAILED clock PERIOD count=%0d/%0d at %0d/%0d",
                  ff_removal.nperiod, ff_recovery.nperiod, ff_removal.t_period, ff_recovery.t_period);
         errors=errors+1;
      end
      if (ff_recovery.nself !== 1 || ff_recovery.t_self !== 15071) begin
         $display("FAILED PERIOD qualified by the delivered clock"); errors=errors+1;
      end
      if (ff_restored.nwidth !== 1 || ff_restored.t_width !== 15012) begin
         $display("FAILED restored WIDTH count=%0d at %0d", ff_restored.nwidth, ff_restored.t_width);
         errors=errors+1;
      end
      if (ff_restored.nself !== 1 || ff_restored.t_self !== 15030 ||
          ff_restored.nperiod !== 1 || ff_restored.t_period !== 15030) begin
         $display("FAILED clock PERIOD after restoring zero shift"); errors=errors+1;
      end
      if (ff_removal.nasync !== 1 || ff_removal.t_async !== 20091 || ff_recovery.nasync !== 0) begin
         $display("FAILED enabled release WIDTH count=%0d/%0d at %0d",
                  ff_removal.nasync, ff_recovery.nasync, ff_removal.t_async);
         errors=errors+1;
      end
      if (ff_removal.nsh !== 1 || ff_removal.t_sh !== 10000 || ff_removal.nrise !== 0 ||
          ff_recovery.nsh !== 1 || ff_recovery.t_sh !== 10041 || ff_recovery.nrise !== 0 ||
          ff_removal.nrr !== 1 || ff_removal.t_rr !== 30000 || ff_recovery.nrr !== 0) begin
         $display("FAILED shared SETUPHOLD or RECREM"); errors=errors+1;
      end
      if (errors == 0) $display("PASSED");
      $finish(0);
   end
endmodule
