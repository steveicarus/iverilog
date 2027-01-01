// Check that an unsized literal is still rejected in a concatenation after an
// operator that keeps the width of its operand, next to a reduction.

module test;

  wire [63:0] w = {|1, ~1};

  initial begin
    $display("FAILED");
  end

endmodule
