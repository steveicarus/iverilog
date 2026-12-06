// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module tb;
   reg clk, d, q, rise_note, fall_note;
   wire dclk, dd;
   time clock_time;
   always @(posedge dclk) begin clock_time=$time; q <= dd; end
   specify
      $setuphold(posedge clk, posedge d, 0, 64, rise_note,,, dclk, dd);
      $setuphold(posedge clk, negedge d, -4, 236, fall_note,,, dclk, dd);
   endspecify
   initial begin
      clk=0; d=0; rise_note=0; fall_note=0;
      #1;
      $shc_population("tb",2);
      $shc_watch("tb","setuphold","clk","posedge","d","posedge",
                 0,0,64,64,"rise_note",1'b0,1,1000);
      $shc_watch("tb","setuphold","clk","posedge","d","negedge",
                 0,0,236,236,"fall_note",1'b0,0);
      $shc_start;
      // Moving the reference to 1005 would sample 1 and lose the first
      // declaration's HOLD violation. Both edges occur at 1000, in this order.
      #999 clk=1;
      #0 d=1;
      #100;
      if (clock_time !== 1000 || q !== 1'b0) begin
         $display("FAILED: zero-SETUP sibling sampled a different bit");
         $finish;
      end
      $shc_finish;
      $finish(0);
   end
endmodule
