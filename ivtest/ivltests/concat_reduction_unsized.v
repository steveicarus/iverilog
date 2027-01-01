// Check that a reduction or logical negation of an unsized literal can be
// used in a concatenation. The result of these operators is always one bit
// wide, whatever the width of the operand is.

module test;

  reg failed;

  `define check(expr, exp) \
    if ($bits(expr) !== $bits(exp) || (expr) !== (exp)) begin \
      $display("FAILED(%0d). got %b, expected %b", `__LINE__, expr, exp); \
      failed = 1'b1; \
    end

  wire [1:0] w = {1'b0, |1};

  initial begin
    failed = 1'b0;

    `check({&1}, 1'b0)
    `check({|1}, 1'b1)
    `check({^1}, 1'b1)
    `check({~&1}, 1'b1)
    `check({~|1}, 1'b0)
    `check({~^1}, 1'b0)
    `check({^~1}, 1'b0)
    `check({!1}, 1'b0)

    // Negate the operand, or the result
    `check({|(~1)}, 1'b1)
    `check({~(|1)}, 1'b0)

    // More than one operand, and replication
    `check({1'b0, |1}, 2'b01)
    `check({|1, !1}, 2'b10)
    `check({2{|1}}, 2'b11)

    #1;
    `check(w, 2'b01)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
