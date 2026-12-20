// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps

module sample_ff(input clk, d, setn, en, output reg q);
   wire dc, dd, da;
   reg nr, nf, na, nw;
   time edge_time;

   initial begin nr = 0; nf = 0; na = 0; nw = 0; end
   always @(posedge dc) edge_time = $time;
   always @(posedge dc or negedge da)
     if (!da) q <= 1;
     else q <= dd;

   specify
      $setuphold(posedge clk, posedge d, 273, 26, nr,,, dc, dd);
      $setuphold(posedge clk, negedge d, 224, 26, nf,,, dc, dd);
      $recrem(posedge setn, posedge clk, 0, 0, na,,, da, dc);
      $width(posedge clk &&& (en === 1'b1), 30, 0, nw);
   endspecify
endmodule

module tb;
   reg clk, d, setn, en, sample, captured, failed;
   wire q;
   sample_ff u(clk, d, setn, en, q);
   always @(posedge sample) captured <= q;
   always @(u.nr or u.nf or u.na or u.nw)
     if ($time) begin
        $display("FAILED unexpected timing notifier at %0t", $time);
        failed = 1;
     end

   initial begin
      failed = 0;
      $sdf_annotate("ivltests/recrem_sdf_startup_signed_sample.sdf", tb);
      #50 en = 0; sample = 0;
      #50 d = 0;
      #100 clk = 0;
      #300 setn = 0;
      #7500 setn = 1;
      #2000 clk = 1;
      #12 clk = 0;  // This short pulse is ignored while en is low.
      // Sample at 10020 ps, before the shifted clock arrives.
      #8 sample = 1;
      #40;
      if (captured !== 1) begin
         $display("FAILED receiver captured %b, expected 1", captured);
         failed = 1;
      end
      if (u.edge_time !== 10041 || q !== 0) begin
         $display("FAILED clock at %0d Q=%b, expected 10041 and 0",
                  u.edge_time, q);
         failed = 1;
      end
      if (!failed) $display("PASSED");
   end
endmodule
