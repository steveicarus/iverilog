// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1s/1fs
module test;
   time saved;

   initial begin
      // 10000 seconds is 10^19 ticks, with bit 63 set.
      #10000;
      saved = $time;
      if (saved !== 10000)
        $display("FAILED: expected 10000, got %0d", saved);
      else
        $display("PASSED");
   end
endmodule
