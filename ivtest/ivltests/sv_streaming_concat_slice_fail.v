// Check that it is an error if the slice size of a streaming concatenation is
// zero.

module test;

  logic [7:0] a, r;

  initial begin
    r = {<<0{a}}; // Error: the slice size must be greater than zero
    $display("FAILED");
  end

endmodule
