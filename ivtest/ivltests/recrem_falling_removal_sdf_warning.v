// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`include "ivltests/recrem_falling_control_width.v"

module warning_tb;
   reg en, d, rn;
   wire q;
   time released;
   integer violations;
   latch_cell u(en,d,rn,q);

   always @(posedge u.dr) released = $time;
   always @(u.rr_n) if ($time) violations = violations + 1;

   initial begin
      violations = 0;
`ifdef ONE_TICK
      $sdf_annotate("ivltests/recrem_falling_removal_sdf_tick.sdf", u);
`endif
      rn = 0; en = 1; d = 1;
      #1;
`ifndef ONE_TICK
      $sdf_annotate("ivltests/recrem_falling_removal.sdf", u);
`endif
      // A retained 13 ps removal would report a violation 6 ps after closing.
      #19999 en = 0;
      #6 rn = 1;
      #200;
      if (released === 20006 && q === 0 && violations == 0)
        $display("PASSED");
      else
        $display("FAILED: release=%0d q=%b violations=%0d", released, q, violations);
   end
endmodule
