// Check that continuous assignments to a select of a packed struct member
// with an out of range or non-constant index are reported (issue #1937).

module test;

  struct packed { logic [10:7] hi; logic [1:0][3:0] b; } s;
  logic       d;
  logic [3:0] x;
  wire  [1:0] i;

  assign s.hi[11] = d;
  assign s.hi[6] = d;
  assign s.b[2] = x;
  assign s.b[i] = x;

endmodule
