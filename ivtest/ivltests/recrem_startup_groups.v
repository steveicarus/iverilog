// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps

// The same release at 980 ps can be observed on either side of the
// clock at 1000 ps. A PERIOD on reset excludes only the falling group.
module rising_group(input clk, d, rn, output reg q);
   reg notify;
   wire dc, dd, dr;
   time released;
   initial notify = 0;
   always @(posedge dr) released = $time;
   always @(posedge dc or negedge dr)
     if (!dr) q <= 0; else q <= dd;
   specify
      $setuphold(posedge clk, posedge d, 0, 0,,,, dc, dd);
      $setuphold(posedge clk, negedge d, 0, 0,,,, dc, dd);
      $recrem(posedge rn, posedge clk, 0, 0, notify,,, dr, dc);
      $width(posedge rn, 10);
      $period(posedge rn, 20);
   endspecify
endmodule

module falling_group(input clk, d, rn, output reg q);
   reg notify;
   wire dc, dd, dr;
   time released;
   initial notify = 0;
   always @(posedge dr) released = $time;
   always @(dc or dd or dr)
     if (!dr) q <= 0; else if (dc) q <= dd;
   specify
      $setuphold(negedge clk, posedge d, 0, 0,,,, dc, dd);
      $setuphold(negedge clk, negedge d, 0, 0,,,, dc, dd);
      $recrem(posedge rn, negedge clk, 0, 0, notify,,, dr, dc);
      $width(posedge rn, 10);
   endspecify
endmodule

module falling_period(input clk, d, rn, output reg q);
   reg notify;
   wire dc, dd, dr;
   time released, violation;
   initial notify = 0;
   always @(posedge dr) released = $time;
   always @(notify) if ($time) violation = $time;
   always @(dc or dd or dr)
     if (!dr) q <= 0; else if (dc) q <= dd;
   specify
      $setuphold(negedge clk, posedge d, 0, 0,,,, dc, dd);
      $setuphold(negedge clk, negedge d, 0, 0,,,, dc, dd);
      $recrem(posedge rn, negedge clk, 0, 0, notify,,, dr, dc);
      $width(posedge rn, 10);
      $period(posedge rn, 20);
   endspecify
endmodule

module setup_group(input clk, d, output reg q);
   wire dc, dd;
   time sampled;
   always @(posedge dc) begin sampled = $time; q <= dd; end
   specify
      $setuphold(posedge clk, posedge d, 0, 0,,,, dc, dd);
      $setuphold(posedge clk, negedge d, 0, 0,,,, dc, dd);
   endspecify
endmodule

module tb;
   reg clk, gate, d, rn, k;
   wire qr, qf, qp, qs;
   reg failed;
   rising_group r(clk,d,rn,qr);
   falling_group f(gate,d,rn,qf);
   falling_period p(gate,d,rn,qp);
   setup_group s(k,d,qs);

   initial begin
      failed = 0;
      $sdf_annotate("ivltests/recrem_startup_groups.sdf",tb);
      #100 clk=0; gate=1; rn=0; d=1; k=0;
      #880 rn=1;
      #20 clk=1; gate=0;
      #2000 k=1;
      #2 d=0;
      #300;
      if (r.released !== 1021 || f.released !== 1021 || p.released !== 980) begin
         $display("FAILED releases %0d/%0d/%0d", r.released, f.released, p.released);
         failed = 1;
      end
      if ({qr,qf,qp} !== 3'b001) begin
         $display("FAILED samples %b%b%b", qr, qf, qp);
         failed = 1;
      end
      if ({r.notify,f.notify,p.notify} !== 3'b001 || p.violation !== 1000) begin
         $display("FAILED notifiers %b%b%b at %0d", r.notify, f.notify, p.notify, p.violation);
         failed = 1;
      end
      if (s.sampled !== 3005 || qs !== 0) begin
         $display("FAILED independent SETUPHOLD at %0d Q=%b", s.sampled, qs);
         failed = 1;
      end
      if (!failed) $display("PASSED");
      $finish(0);
   end
endmodule
