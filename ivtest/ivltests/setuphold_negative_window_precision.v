// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ns/10ps
module precision_ff(input C, D, output reg Q);
  wire dc, dd;
  reg n;
  initial n = 0;
  always @(posedge dc) Q <= dd;
  specify
    $setuphold(posedge C, posedge D, 0, 0, n,,, dc, dd);
  endspecify
endmodule

`timescale 1ps/1ps
module tb;
  reg c, d;
  wire q, qr;
  precision_ff u(c,d,q);
  precision_ff rounded(c,d,qr);
  integer arrivals, failed;
  time expected_arrival;
  always @(posedge u.dd) begin
    arrivals = arrivals + 1;
    if ($time != expected_arrival) begin
      $display("FAILED: delayed D at %0d ps, expected %0d ps", $time, expected_arrival);
      failed = 1;
    end
  end
  task sample;
    input expected_q;
    begin
      c=1;
      #2;
      if (q !== expected_q || qr !== 1'b1) begin
        $display("FAILED: Q=%b/%b at %0d ps", q,qr,$time);
        failed=1;
      end
      c=0; d=0;
    end
  endtask
  initial begin
    arrivals=0; failed=0;
    $sdf_annotate("ivltests/setuphold_negative_window_precision.sdf", tb);
    #1; c=0; d=0;
    $shc_watch("tb.u", "setuphold", "C","posedge","D","posedge", 0.060,60,-0.050,0,"n",1'b0,1,1000);
    $shc_watch("tb.rounded", "setuphold", "C","posedge","D","posedge", 0.060,60,0,0,"n",1'b0,2,1000,3000);
    $shc_start;
    expected_arrival=996;
    #944 d=1; #55 sample(1); // interior
    expected_arrival=1991;
    #938 d=1; #60 sample(1); // left endpoint
    expected_arrival=3001;
    #948 d=1; #50 sample(0); // right endpoint
    if (arrivals != 3) begin
      $display("FAILED: observed %0d delayed D rises", arrivals);
      failed=1;
    end
    if (!failed) $shc_finish;
    $finish(0);
  end
endmodule
