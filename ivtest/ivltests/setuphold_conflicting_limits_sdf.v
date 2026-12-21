// The two $setuphold checks of a latch share the delayed copy of the data.
// The negative HOLD for a rising edge needs a delay that leaves no room for
// the limits for a falling edge. SDF must not drop those, or violations go
// unnoticed. It uses zero for the negative HOLD, and says so.
`timescale 1ns/1ps
module lat(output Q, input D, input G);
  reg q, n;
  wire dD, dG;
  assign Q = q;
  always @* if (dG) q = dD;
  specify
    (D => Q) = 0;
    $setuphold(negedge G, posedge D, 0, 0, n,,, dG, dD);
    $setuphold(negedge G, negedge D, 0, 0, n,,, dG, dD);
  endspecify
endmodule

module t;
  reg D, G;
  wire q1, q2;
  lat u1(q1, D, G);
  lat u2(q2, D, G);
  initial $sdf_annotate("ivltests/setuphold_conflicting_limits_sdf.sdf");
  initial begin
    #1 G = 1; D = 1;
    #10 G = 0;
    // Both latches: falling D 10 ps after closing, inside HOLD (20 ps).
    #0.010 D = 0;
    #10 G = 1;
    // Rising D 100 ps before closing. That is allowed, but reported.
    #9.900 D = 1; #0.100 G = 0;
    #10 $finish(0);
  end
endmodule
