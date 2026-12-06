// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module negative_setup_ff(clk, d, q);
   parameter SR=99, HR=64, SF=-4, HF=236;
   input clk, d;
   output reg q;
   wire dclk, dd;
   reg rise_note, fall_note;
   time clock_time, data_time;
   initial begin rise_note=0; fall_note=0; end
   always @(posedge dclk) begin clock_time=$time; q <= dd; end
   always @(negedge dd) data_time=$time;
   specify
      $setuphold(posedge clk, posedge d, SR, HR, rise_note,,, dclk, dd);
      $setuphold(posedge clk, negedge d, SF, HF, fall_note,,, dclk, dd);
   endspecify
endmodule

module probe;
   parameter SR=99, HR=64, SF=-4, HF=236, SHIFT=5;
   reg clk, d;
   wire q;
   negative_setup_ff #(SR,HR,SF,HF) u(clk,d,q);

   // One falling data edge at clock+offset. At entry d is high and clk low.
   task fall_at;
      input integer offset;
      input sampled_bit;
      time k;
      begin
         k=$time;
         clk=1;
         #offset d=0;
         #(350-offset);
         if (u.clock_time !== k+SHIFT || u.data_time !== k+offset ||
             q !== sampled_bit) begin
            $display("FAILED %m: CLK/D/Q at %0d = %0d/%0d/%b",
                     k, u.clock_time, u.data_time, q);
            $finish;
         end
         clk=0;
         #100 d=1;
         #550;
      end
   endtask

   initial begin
      clk=0; d=1;
      #3000;
      // At K+2, the raw clock has passed, but the delayed clock samples 0.
      fall_at(2, 0);
      // Raw forbidden interval: K-SF < data < K+HF. Both endpoints are safe.
      fall_at(-SF, 0);
      fall_at(-SF+2, 1);
      fall_at(HF-2, 1);
      fall_at(HF, 1);
      fall_at(HF+2, 1);

      // A rising data edge 10 ps BEFORE the next raw clock is in its window.
      // Its callback occurs at the shared delayed clock, even though SR>0.
      d=0;
      #990 d=1;
      #10 clk=1;
   end
endmodule

module tb;
   probe a();
   probe #(109,60,-8,254,9) b();

   initial begin
      #1;
      $shc_population("tb.a.u", 2);
      $shc_watch("tb.a.u","setuphold","clk","posedge","d","posedge",
                 99,99,64,64,"rise_note",1'b0,1,10005);
      $shc_watch("tb.a.u","setuphold","clk","posedge","d","negedge",
                 -4,0,236,236,"fall_note",1'b0,2,5006,6234);
      $shc_population("tb.b.u", 2);
      $shc_watch("tb.b.u","setuphold","clk","posedge","d","posedge",
                 109,109,60,60,"rise_note",1'b0,1,10009);
      $shc_watch("tb.b.u","setuphold","clk","posedge","d","negedge",
                 -8,0,254,254,"fall_note",1'b0,2,5010,6252);
      $shc_start;
      #10100;
      $shc_finish;
      $finish;
   end
endmodule
