// A negative HOLD on a $setuphold whose delayed data is shared with a
// second $setuphold and whose delayed clock is shared with a $recrem.
// The first HOLD needs a data shift that leaves the other check's SETUP
// negative, and the data has already been delivered when the second
// HOLD is applied. SDF uses zero for each HOLD that VVP cannot apply and
// keeps the SETUP, as IEEE 1800 does for unsatisfiable negative limits.
`timescale 1ns/1ps
`celldefine
module lat(output reg Q, input D, input GATE, input RESET_B);
  reg notifier;
  wire delayed_D, delayed_GATE, delayed_RESET_B;
  always @* if (!delayed_RESET_B) Q = 1'b0; else if (delayed_GATE) Q = delayed_D;
  specify
    (D => Q) = 0;
    (negedge RESET_B => (Q+:1'b0)) = 0;
    (posedge GATE => (Q+:D)) = 0;
    $setuphold (negedge GATE, posedge D, 0, 0, notifier,,, delayed_GATE, delayed_D);
    $setuphold (negedge GATE, negedge D, 0, 0, notifier,,, delayed_GATE, delayed_D);
    $recrem (posedge RESET_B, negedge GATE, 0, 0, notifier,,, delayed_RESET_B, delayed_GATE);
  endspecify
endmodule
`endcelldefine

module tb;
  reg D = 0, GATE = 0, RESET_B = 0;
  wire Q;
  lat u(.Q(Q), .D(D), .GATE(GATE), .RESET_B(RESET_B));
  initial begin
    $sdf_annotate("ivltests/setuphold_negative_hold_shared_sdf.sdf", u);
    #5 RESET_B = 1;
    #5 GATE = 1; #1 D = 1; #4 GATE = 0;
    #0.2 D = 0;
    #5 GATE = 1; #5 D = 1; #5 GATE = 0;
    #10 $finish(0);
  end
  always @(Q) $display("%0t Q=%b", $realtime*1000, Q);
endmodule
