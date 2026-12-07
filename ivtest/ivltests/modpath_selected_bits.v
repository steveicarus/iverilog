// Two events are outstanding on the same output vector at 101 ps.
`timescale 1ps/1ps
module bits(input [4:5] A, B, output [1:0] Z);
  buf (Z[0], A[5]); buf (Z[1], B[4]);
  specify
    (A[5] => Z[0]) = (3,5);
    (B[4] => Z[1]) = (7,11);
  endspecify
endmodule

module top;
  reg [4:5] a;
  wire [1:0] z;
  reg [4:5] b;
  bits u(a,b,z);
  integer low_changes = 0, high_changes = 0;
  integer errors = 0;
`ifdef ANNOTATE_SELECTED
  parameter rise = 31, fall = 37;
  // The neighbor already has an event due at 103 ps.
  initial #101 $sdf_annotate("ivltests/modpath_selected_bits.sdf",u);
`else
  parameter rise = 7, fall = 11;
`endif
  always @(z[0]) if ($time >= 100) begin
    if (low_changes == 0 && ($time != 103 || z[0] !== 1'b1) ||
        low_changes == 1 && ($time != 205 || z[0] !== 1'b0))
      begin
        $display("FAILED neighbor bit Z[0]=%b at %0d", z[0], $time);
        errors = errors + 1;
      end
    low_changes = low_changes + 1;
  end
  always @(z[1]) if ($time >= 100) begin
    if (high_changes == 0 && ($time != 101+rise || z[1] !== 1'b1) ||
        high_changes == 1 && ($time != 200+fall || z[1] !== 1'b0))
      begin
        $display("FAILED selected bit Z[1]=%b at %0d", z[1], $time);
        errors = errors + 1;
      end
    high_changes = high_changes + 1;
  end
  initial begin
    a = 0; b = 0;
    #100 a[5] = 1;
    #1; #0 b[4] = 1;
    #99 begin a = 0; b = 0; end
    #100;
    if (z !== 0 || low_changes != 2 || high_changes != 2) begin
      $display("FAILED final Z=%b, changes %0d/%0d", z, low_changes, high_changes);
      errors = errors + 1;
    end
    if (errors == 0) $display("PASSED");
    $finish(0);
  end
endmodule
