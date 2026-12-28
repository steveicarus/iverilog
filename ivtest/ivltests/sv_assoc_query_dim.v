// Check explicit dimensions and $increment for integral-index
// associative arrays (IEEE 1800-2023 20.7).

module test;

  bit failed = 1'b0;

  `define check(expr, exp) \
    if ((expr) !== (exp)) begin \
      $display("FAILED(%0d): %s is %0d, expected %0d", `__LINE__, \
               `"expr`", expr, exp); \
      failed = 1'b1; \
    end

  int asi[int];
  bit [7:0] au8[bit [7:0]];
  shortint as16[shortint];
  logic [3:0] au4[logic [3:0]];

  initial begin
    asi[5] = 50;
    asi[-7] = 70;
    asi[9] = 90;

    `check($increment(asi), -1)
    `check($increment(asi, 1), -1)
    `check($increment(au8), -1)
    `check($increment(au4), -1)

    // Dimension 1 is the associative array; the others are the packed
    // dimensions of the element type.
    `check($left(asi, 1), 0)
    `check($right(asi, 1), 2147483647)
    `check($low(asi, 1), -7)
    `check($high(asi, 1), 9)
    `check($size(asi, 1), 3)
    `check($left(asi, 2), 31)
    `check($right(asi, 2), 0)
    `check($low(asi, 2), 0)
    `check($high(asi, 2), 31)
    `check($increment(asi, 2), 1)
    `check($size(asi, 2), 32)
    `check($size(au8, 2), 8)
    `check($size(as16, 2), 16)
    `check($right(au4, 2), 0)
    `check($left(au4, 2), 3)
    `check($increment(au4, 2), 1)
    `check($left(asi, 3), 'x)
    `check($right(asi, 3), 'x)
    `check($low(asi, 3), 'x)
    `check($high(asi, 3), 'x)
    `check($increment(asi, 3), 'x)
    `check($size(asi, 3), 'x)
    `check($size(asi, 0), 'x)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
