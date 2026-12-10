// Check that a streaming concatenation is not accepted as a gate terminal.

module test;

  logic [1:0] a;
  wire o;

  and g(o, {<<{a}}, 1'b1); // Error: not the source of an assignment

  initial $display("FAILED");

endmodule
