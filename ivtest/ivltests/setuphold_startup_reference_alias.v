// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module observed(clk, other, d, q);
  input clk, other, d;
  output reg q;
  wire dc,dd;
  reg note;
  initial note=0;
  time last_clock;
  always @(posedge dc) begin
    last_clock=$time;
    q<=dd;
  end
  specify
    $setuphold(posedge clk, negedge d, 0,0,note,,,dc,dd);
    $hold(posedge other, negedge d, 1);
  endspecify
endmodule
module tb;
  reg clk, other, d;
  wire q0,q1;
  observed distinct(clk,other,d,q0), tied(clk,clk,d,q1);
  initial begin
    // The two tied-clock writes report the same error. Check each
    // separately and keep both in the readback test.
`ifndef FRACTIONAL_ONLY
    // A second formal pin consumes the same physical clock inside tied only.
    $shc_put("tb.tied",-4,236,"real");
`endif
`ifndef INTEGER_ONLY
    // Rounding SETUP to zero must not let HOLD change on the tied clock.
    $shc_put("tb.tied",-0.4,236,"real");
`endif
`ifndef CHECK_DIAGNOSTICS
    $shc_put("tb.distinct",-4,236,"real");
    clk=0; other=0; d=1;
    #1;
    $shc_watch("tb.tied","setuphold","clk","posedge","d","negedge",
               0,0,0,0,"note",1'b0,0);
    $shc_watch("tb.distinct","setuphold","clk","posedge","d","negedge",
               -4,0,236,236,"note",1'b0,0);
    $shc_watch("tb.tied","hold","other","posedge","d","negedge",1,1,"",1'bx,0);
    $shc_watch("tb.distinct","hold","other","posedge","d","negedge",1,1,"",1'bx,0);
    $shc_start;
    #999 clk=1;
    #2 d=0;
    #10;
    if (tied.last_clock !== 1000 || distinct.last_clock !== 1005 || {q0,q1} !== 2'b01)
      $display("FAILED: clock=%0d/%0d Q=%b%b",tied.last_clock,distinct.last_clock,q0,q1);
    else
      $shc_finish;
`endif
    $finish(0);
  end
endmodule
