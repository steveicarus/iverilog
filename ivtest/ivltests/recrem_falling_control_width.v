// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module latch_cell(input en, d, rn, output reg q);
   wire de, dd, dr;
   wire select_0 = !d && !en;
   wire select_1 =  d && !en;
   reg pos_n, neg_n, rr_n, low_0, low_1, low_all, high_all, extra_n;
   initial begin
      pos_n=0; neg_n=0; rr_n=0; low_0=0; low_1=0; low_all=0; high_all=0;
   end

   always @(de or dd or dr)
     if (!dr) q <= 0; else if (de) q <= dd;
   specify
      $setuphold(negedge en &&& rn, posedge d &&& rn, 401, 1, pos_n,,, de, dd);
      $setuphold(negedge en &&& rn, negedge d &&& rn, 401, 1, neg_n,,, de, dd);
`ifdef ANNOTATE_REMOVAL
      $recrem(posedge rn, negedge en, 418, 13, rr_n,,, dr, de);
`else
      $recrem(posedge rn, negedge en, 418, -357, rr_n,,, dr, de);
`endif
      $width(negedge rn &&& select_0, 60, 0, low_0);
      $width(negedge rn &&& select_1, 60, 0, low_1);
      $width(negedge rn, 60, 0, low_all);
      $width(posedge en, 60, 0, high_all);
`ifdef EXTRA_ROLE
      $period(posedge rn, 1, extra_n);
`endif
   endspecify
endmodule

module tb;
   reg en, d, rn;
   wire q;
   latch_cell u(en,d,rn,q);
   time release_at, rr_at, low_at, zero_at, one_at, high_at;
   integer rr_count;
   reg failed;
   always @(posedge u.dr) release_at=$time;
   always @(u.rr_n) if ($time) begin rr_at=$time; rr_count=rr_count+1; end
   always @(u.low_all) if ($time) low_at=$time;
   always @(u.low_0) if ($time) zero_at=$time;
   always @(u.low_1) if ($time) one_at=$time;
   always @(u.high_all) if ($time) high_at=$time;

   initial begin
      failed=0; rr_count=0; rr_at=0; zero_at=0; one_at=0; low_at=0; high_at=0;
`ifdef ANNOTATE_REMOVAL
`ifdef VPI_REMOVAL
      $rrc_put("tb.u",418,-357,"real");
`else
      $sdf_annotate("ivltests/recrem_falling_removal.sdf",u);
`endif
`endif
      rn=0; en=1; d=1;
      #19644 rn=1; #356 en=0;
      #20;
`ifdef EXTRA_ROLE
      if (q !== 1 || release_at !== 19644 || rr_count !== 1 || rr_at !== 20000) begin
`else
      if (q !== 0 || release_at !== 20002 || rr_count !== 0) begin
`endif
         $display("FAILED outside: q=%b release=%0d rr=%0d@%0d", q, release_at, rr_count, rr_at);
         failed=1;
      end
      #6480 rn=0; #1500 en=1; #1641 rn=1; #359 en=0;
      #1;
`ifdef EXTRA_ROLE
      if (q !== 1 || release_at !== 29641 || rr_count !== 2 || rr_at !== 30000) begin
`else
      if (q !== 1 || release_at !== 29999 || rr_count !== 1 || rr_at !== 30000) begin
`endif
         $display("FAILED inside: q=%b release=%0d rr=%0d@%0d", q, release_at, rr_count, rr_at);
         failed=1;
      end
      // The pulse traverses the delayed control while its raw qualifier changes.
      #2999 d=0; #2000 rn=0; #30 rn=1; #70 d=1;
      #4900 en=1; #30 en=0; #1;
`ifdef EXTRA_ROLE
      if (zero_at !== 35030 || one_at !== 0 || low_at !== 35030 || high_at !== 40030) begin
`else
      if (zero_at !== 0 || one_at !== 35388 || low_at !== 35388 || high_at !== 40030) begin
`endif
         $display("FAILED width: conditions=%0d/%0d control=%0d clock=%0d",
                  zero_at,one_at,low_at,high_at);
         failed=1;
      end
      if (!failed) $display("PASSED");
      $finish;
   end
endmodule
