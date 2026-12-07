// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module tb;
  reg clk, d, notifier;
  wire delayed_clk, delayed_d;

  specify
    $setuphold(posedge clk, posedge d, 131, -31, notifier,,, delayed_clk, delayed_d);
  endspecify

  initial begin
    clk = 0;
    d = 0;
    notifier = 0;
    #60 $my_monitor(d, delayed_d);

    // Both transitions occur at 100 ps; the second follows in the inactive region.
    #40 d = 1;
    #0 d = 0;
    // A sustained transition also checks the shared 32 ps data delay.
    #100 d = 1;
    #100 d = 0;
    #100 clk = 1;
    #1;
    if (notifier !== 0 || delayed_d !== 0)
      $display("FAILED: unexpected notifier or final data");
    else
      $display("PASSED");
  end
endmodule
