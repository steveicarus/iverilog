// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ns/1ps
module checks(input W, P);
  reg nw, np;
  initial begin nw = 0; np = 0; end
  specify
    $width(posedge W, 0.001, 0, nw);
    $period(posedge P, 0.001, np);
  endspecify
endmodule

`timescale 1ps/1ps
module top;
  reg w, p;
  checks tie(w, p);
  checks below(w, p);

  initial begin
    w = 0;
    p = 0;
    $sdf_annotate("ivltests/sdf_tchk_half.sdf", top);
    // A 3 ps pulse and period violate a 3.5 ps limit rounded to 4 ps.
    // At 3499 fs both limits round to 3 ps.
    #10 w = 1;
    #3 w = 0;
    #5 p = 1;
    #1 p = 0;
    #2 p = 1;
    #1;
    if ({tie.nw, tie.np} !== 2'b11)
      $display("FAILED at 3500 fs, WIDTH=%b PERIOD=%b", tie.nw, tie.np);
    if ({below.nw, below.np} !== 2'b00)
      $display("FAILED at 3499 fs, WIDTH=%b PERIOD=%b", below.nw, below.np);
    if ({tie.nw, tie.np, below.nw, below.np} === 4'b1100)
      $display("PASSED");
  end
endmodule
