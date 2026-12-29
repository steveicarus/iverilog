// Check that selecting from a concatenation requires SystemVerilog.

module test;

  reg [3:0] a, b;
  reg r;

  initial r = {a, b}[1];

endmodule
