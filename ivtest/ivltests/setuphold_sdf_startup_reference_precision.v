// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module probe(input c, input d, output dc);
 wire dd;
 specify
   $setuphold(posedge c, negedge d, 0, 0,,,, dc, dd);
 endspecify
endmodule
module tb;
 reg c1,c2,c3,c4,d1,d2,d3,d4;
 wire o1,o2,o3,o4;
 probe odd(c1,d1,o1), even(c2,d2,o2), tiny(c3,d3,o3), invalid(c4,d4,o4);
 time t1,t2,t3,t4;
 always @(posedge o1) t1=$time;
 always @(posedge o2) t2=$time;
 always @(posedge o3) t3=$time;
 always @(posedge o4) t4=$time;
 initial begin
   $shc_exact_set("tb.odd",0,11,32'h00200000,1);
   $shc_exact_set("tb.even",0,12,32'h00200000,2);
   $shc_exact_set("tb.tiny",0,13,32'h00200000,3);
   $shc_exact_set("tb.invalid",0,14,0,17);
   $sdf_annotate("ivltests/setuphold_sdf_startup_reference_precision.sdf",tb);
`ifndef CHECK_DIAGNOSTICS
   $shc_exact_expect("tb.odd",0,11,32'h00200000,1);
   $shc_exact_expect("tb.even",0,0,32'h00200000,2);
   $shc_exact_expect("tb.tiny",0,0,32'h00200000,3);
   // On an initially unsigned pair, retain SDF's existing recovery for
   // an explicitly negative SETUP and HOLD in the same entry.
   $shc_exact_expect("tb.invalid",0,0,0,0);
   {c1,c2,c3,c4,d1,d2,d3,d4}=0;
   #100 {c1,c2,c3,c4}=15;
   #20;
   if (t1 !== 100 || t2 !== 105 || t3 !== 100 || t4 !== 100) begin
      $display("FAILED: clock deliveries %0d %0d %0d %0d", t1,t2,t3,t4);
      $finish;
   end
   $shc_exact_finish;
`endif
   $finish(0);
 end
endmodule
