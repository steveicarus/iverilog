// Check the array query functions on associative arrays with integral
// index types (IEEE 1800-2023 20.7).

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
  byte abyte[byte];
  bit signed [7:0] as8[bit signed [7:0]];
  logic [3:0] au4[logic [3:0]];

  class C;
    static int a[int];
  endclass

  initial begin
    // Empty arrays: left is 0, right the key type maximum, low/high x.
    `check($size(asi), 0)
    `check($left(asi), 0)
    `check($right(asi), 2147483647)
    `check($low(asi), 'x)
    `check($high(asi), 'x)
    `check($dimensions(asi), 2)
    `check($unpacked_dimensions(asi), 1)

    `check($right(au8), 255)
    `check($low(au8), 'x)
    `check($high(au8), 'x)
    `check($right(as16), 32767)
    `check($right(abyte), 127)
    `check($right(as8), 127)
    `check($right(au4), 15)

    // Values are ordered as keys, and low/high follow the allocated keys.
    asi[5] = 50;
    asi[-7] = 70;
    asi[9] = 90;
    `check($size(asi), 3)
    `check($left(asi), 0)
    `check($right(asi), 2147483647)
    `check($low(asi), -7)
    `check($high(asi), 9)

    au8[5] = 1;
    au8[200] = 2;
    `check($size(au8), 2)
    `check($low(au8), 5)
    `check($high(au8), 200)

    as16[-2] = 1;
    as16[7] = 2;
    `check($size(as16), 2)
    `check($low(as16), -2)
    `check($high(as16), 7)

    abyte[-5] = 1;
    abyte[100] = 2;
    `check($low(abyte), -5)
    `check($high(abyte), 100)

    as8[-5] = 1;
    as8[100] = 2;
    `check($low(as8), -5)
    `check($high(as8), 100)

    au4[3] = 1;
    au4[12] = 2;
    `check($low(au4), 3)
    `check($high(au4), 12)

    // Deleting keys updates low/high, and deleting all gives x.
    asi.delete(-7);
    `check($size(asi), 2)
    `check($low(asi), 5)
    `check($high(asi), 9)
    asi.delete(9);
    `check($low(asi), 5)
    `check($high(asi), 5)
    asi.delete(5);
    `check($size(asi), 0)
    `check($low(asi), 'x)
    `check($high(asi), 'x)
    `check($left(asi), 0)
    `check($right(asi), 2147483647)

    // Static class property associative array.
    C::a[3] = 4;
    C::a[-1] = 5;
    `check($size(C::a), 2)
    `check($left(C::a), 0)
    `check($right(C::a), 2147483647)
    `check($low(C::a), -1)
    `check($high(C::a), 3)

    // Automatic associative array in a nested block.
    begin : local_test
      int local_a[int];
      local_a[2] = 1;
      `check($size(local_a), 1)
      `check($right(local_a), 2147483647)
      `check($low(local_a), 2)
      `check($high(local_a), 2)
      local_a.delete();
      `check($size(local_a), 0)
      `check($low(local_a), 'x)
      `check($high(local_a), 'x)
    end

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
