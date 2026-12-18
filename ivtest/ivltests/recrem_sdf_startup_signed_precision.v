// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module signed_precision(input clk,d,a, output dc,da);
   wire dd;
   specify
      $setuphold(posedge clk,posedge d,261,43,,,,dc,dd);
      $setuphold(posedge clk,negedge d,205,45,,,,dc,dd);
      $recrem(posedge a,posedge clk,0,0,,,,da,dc);
   endspecify
endmodule

module tb;
   reg clk,d,a;
   wire [3:0] clock_out,async_out;
   signed_precision odd_rec(clk,d,a,clock_out[0],async_out[0]);
   signed_precision even_rec(clk,d,a,clock_out[1],async_out[1]);
   signed_precision odd_rem(clk,d,a,clock_out[2],async_out[2]);
   signed_precision even_rem(clk,d,a,clock_out[3],async_out[3]);
   time clock_time[0:3], async_time[0:3];
   always @(posedge clock_out[0]) clock_time[0]=$time;
   always @(posedge clock_out[1]) clock_time[1]=$time;
   always @(posedge clock_out[2]) clock_time[2]=$time;
   always @(posedge clock_out[3]) clock_time[3]=$time;
   always @(posedge async_out[0]) async_time[0]=$time;
   always @(posedge async_out[1]) async_time[1]=$time;
   always @(posedge async_out[2]) async_time[2]=$time;
   always @(posedge async_out[3]) async_time[3]=$time;

   initial begin
      // A 64-bit integer write retains the low-order bit of 2^53 + 1.
      $rrc_exact_set("tb.odd_rec", 0,11,32'h00200000,1,2);
      $rrc_exact_set("tb.even_rec",0,12,32'h00200000,2,2);
      $rrc_exact_set("tb.odd_rem", 32'h00200000,1,0,13,2);
      $rrc_exact_set("tb.even_rem",32'h00200000,2,0,14,2);
      $sdf_annotate("ivltests/recrem_sdf_startup_signed_precision.sdf",tb);
      $rrc_exact_expect("tb.odd_rec", 0,11,32'h00200000,1,2);
      $rrc_exact_expect("tb.even_rec",0,0,32'h00200000,2,2);
      $rrc_exact_expect("tb.odd_rem", 32'h00200000,1,0,13,2);
      $rrc_exact_expect("tb.even_rem",32'h00200000,2,0,0,2);
      clk=0; d=1; a=0;
      #100 clk=1; #20 a=1; #50;
      if (clock_time[0] !== 100 || clock_time[1] !== 102 ||
          clock_time[2] !== 100 || clock_time[3] !== 100 ||
          async_time[0] !== 120 || async_time[1] !== 120 ||
          async_time[2] !== 120 || async_time[3] !== 168) begin
         $display("FAILED: unexpected delayed clock or release");
      end else $rrc_exact_finish;
      $finish;
   end
endmodule
