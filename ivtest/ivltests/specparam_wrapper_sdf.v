// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps

module leaf #(parameter VALUE = 1) (output q);
   assign q = VALUE;
endmodule

// A parameterized child does not make the parent a different SDF cell.
module checked(input a, output reg n);
   wire unused;
   leaf u(unused);
   initial n = 0;
   specify
      $width(posedge a, 2, 0, n);
   endspecify
endmodule

module delayed(input a, output y);
   wire enabled;
   leaf u(enabled);
   assign y = a & enabled;
   specify
      (a => y) = (2, 3);
   endspecify
endmodule

module wrapper(input a, output n, y);
   specify specparam T = 1; endspecify
   checked c(a, n);
   delayed d(a, y);
endmodule

module tb;
   reg a, failed;
   wire n, y;
   wrapper top(a, n, y);
   initial begin
      failed = 0;
      a = 0;
      #1 $sdf_annotate("ivltests/specparam_wrapper_sdf.sdf", tb);
      #19 a = 1;
      #6;
      if (y !== 0) begin
         $display("FAILED: path delivered before 27 ps");
         failed = 1;
      end
      #2;
      if (y !== 1) begin
         $display("FAILED: path did not rise by 28 ps");
         failed = 1;
      end
      #2 a = 0;
      #1;
      if (n !== 1) begin
         $display("FAILED: 10 ps pulse did not violate 15 ps WIDTH");
         failed = 1;
      end
      if (!failed) $display("PASSED");
      $finish;
   end
endmodule
