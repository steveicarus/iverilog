// Check the width of a power or left shift whose left operand contains an
// unsized literal that needs 32 bits. The expression must be at least as wide
// as the left operand, also when the exponent or shift is not constant, is
// zero, or is negative. Compare with the same expressions with sized literals.

module test;

  reg [127:0] big;
  reg [127:0] one;
  reg [32:0]  a;
  reg [1:0]   e;
  reg [63:0]  res, exp;
  reg [7:0]   res8;
  reg         failed;

  // Constant exponents in continuous assignments.
  wire [15:0] zero_exp = (|($unsigned(1913847926) ** 2'd0)) ? 16'h1 : 16'h2;
  wire [7:0]  shifted = (($signed(1943381786) % 4'h1) / (one | 1'b1)) <<< e;

  task check(input integer idx);
    if (res !== exp) begin
      $display("FAILED: test %0d, expected %h, got %h", idx, exp, res);
      failed = 1'b1;
    end
  endtask

  initial begin
    failed = 1'b0;
    big = 128'h1 << 100;
    one = 128'h1;
    a = 33'd1;
    e = 2'd2;
    #1;

    // The divisor must not be truncated.
    res = (2019726005 / big) ** e;
    exp = 64'd0;
    check(1);

    res = ($signed(2019726005) / big) ** e;
    check(2);

    res = (2019726005 / big) <<< e;
    check(3);

    res = (2019726005 % big) ** e;
    exp = 64'h389c8f7e56a6f3f9;
    check(4);

    res = ($signed(2019726005) / one) ** e;
    check(5);

    res = (-2019726005 % big) ** e;
    check(6);

    res = (2019726005 & big) <<< e;
    exp = 64'd0;
    check(7);

    res = (2019726005 / big) ** 0;
    exp = 64'd1;
    check(8);

    res = $signed(2019726005) ** -1;
    exp = 64'd0;
    check(9);

    res8 = 8'h1 ^ ((a[0] ? a : $signed(1313951758)) ** e);
    res = res8;
    exp = 64'd0;
    check(10);

    res = zero_exp;
    exp = 64'd1;
    check(11);

    res = shifted;
    exp = 64'd0;
    check(12);

    if (!failed)
      $display("PASSED");
  end

endmodule
