// Check that it is an error to cast a streaming concatenation to a type that
// does not have the width of the stream.

module test;

  logic [7:0] a;
  int i;

  initial begin
    i = int'({<<{a}}); // Error: the stream is 8 bits, int is 32 bits
    $display("FAILED");
  end

endmodule
