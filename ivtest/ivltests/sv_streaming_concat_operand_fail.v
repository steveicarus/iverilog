// Check that a streaming concatenation is not accepted as the operand of an
// operator. It needs a cast for that.

module test;

  logic [7:0] a, r;

  initial begin
    r = {<<{a}} + 8'd1; // Error: needs a cast
    $display("FAILED");
  end

endmodule
