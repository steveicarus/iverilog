// Check that an unsupported kind of select of a concatenation is reported.

module test;

  logic [3:0] a, b;
  logic r;

  initial r = {a, b}[$];

endmodule
