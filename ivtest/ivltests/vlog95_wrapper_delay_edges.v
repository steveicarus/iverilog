// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ns/1ps

module leaf #(parameter D = 3) (input a, output q);
   // The first rise happens to equal D in ps. The second does not.
   assign #((D == 3 ? 3 : D-1)*0.001, (D+1)*0.001, (D+2)*0.001) q = a;
endmodule

`timescale 1ps/1ps
module wrapper(input a, output q);
   leaf u(a, q);
endmodule

module tb;
   reg a, failed;
   wire f, s;
   wrapper second(a, s), first(a, f);
   defparam second.u.D = 9;

   integer rise_f, rise_s, fall_f, fall_s, off_f, off_s;
   always @(f) begin
      if (f === 1'b1) rise_f = $time;
      if (f === 1'b0) fall_f = $time;
      if (f === 1'bz) off_f = $time;
   end
   always @(s) begin
      if (s === 1'b1) rise_s = $time;
      if (s === 1'b0) fall_s = $time;
      if (s === 1'bz) off_s = $time;
   end

   initial begin
      failed = 0;
      #2 a = 0;
      #18 a = 1;
      #10 a = 0;
      #12 a = 1'bz;
      #15;
      if (rise_f !== 23 || fall_f !== 34 || off_f !== 47) begin
         $display("FAILED first rise/fall/Z at %0d/%0d/%0d ps",
                  rise_f, fall_f, off_f);
         failed = 1;
      end
      if (rise_s !== 28 || fall_s !== 40 || off_s !== 53) begin
         $display("FAILED second rise/fall/Z at %0d/%0d/%0d ps",
                  rise_s, fall_s, off_s);
         failed = 1;
      end
      if (!failed) $display("PASSED");
      $finish;
   end
endmodule
