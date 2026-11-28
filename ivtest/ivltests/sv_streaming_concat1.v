// Check streaming concatenations as the source of an assignment. These are
// the examples of IEEE 1800-2017 section 11.4.14.2, plus the default slice
// size, slices that do not divide the stream and nested streams.

module test;

  bit failed = 1'b0;

  `define check(expr, exp) \
    if ((expr) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, got %0h, expected %0h", `__LINE__, \
               `"expr`", expr, exp); \
      failed = 1'b1; \
    end

  int j;
  logic [31:0] r32;
  logic [15:0] r16;
  logic [7:0] r8;
  logic [6:0] r7;
  logic [5:0] r6;
  logic [3:0] r4;

  logic [2:0] a3;
  logic [3:0] b4;
  logic [7:0] a8, b8;

  initial begin
    j = {"A", "B", "C", "D"};

    // >> keeps the stream as it is: "A" "B" "C" "D"
    r32 = {>>{j}};
    `check(r32, 32'h41424344)

    // Little endian: "D" "C" "B" "A"
    r32 = {<<byte{j}};
    `check(r32, 32'h44434241)

    // "C" "D" "A" "B"
    r32 = {<<16{j}};
    `check(r32, 32'h43444142)

    // The default slice size is one bit, which is a bit reverse.
    r8 = {<<{8'b0011_0101}};
    `check(r8, 8'b1010_1100)

    // The last, left-most slice only has the two bits that are left.
    r6 = {<<4{6'b11_0101}};
    `check(r6, 6'b0101_11)

    // >> ignores the slice size.
    r6 = {>>4{6'b11_0101}};
    `check(r6, 6'b1101_01)

    // A stream in a stream: bit reverse to 4'b1011, then swap the pairs.
    r4 = {<<2{{<<{4'b1101}}}};
    `check(r4, 4'b1110)

    // Slices of 3 bits from the right: 110, 110 and then 10.
    r8 = {<<3{8'b10_110_110}};
    `check(r8, 8'b110_110_10)

    // The border of a slice does not have to be the border of an operand.
    // The stream is 101_0011, the slices are 10011 and then 10.
    a3 = 3'b101;
    b4 = 4'b0011;
    r7 = {<<5{a3, b4}};
    `check(r7, 7'b10011_10)

    // A slice that is as large as the stream, or larger, changes nothing.
    r7 = {<<7{a3, b4}};
    `check(r7, 7'b101_0011)
    r7 = {<<64{a3, b4}};
    `check(r7, 7'b101_0011)

    // The operands are packed left to right.
    a8 = 8'h12;
    b8 = 8'h34;
    r16 = {>>{a8, b8}};
    `check(r16, 16'h1234)
    r16 = {<<8{a8, b8}};
    `check(r16, 16'h3412)
    r16 = {<<{a8, b8}};
    `check(r16, 16'h2c48)

    // Nested streams and concatenations are operands like any other.
    r16 = {>>{{<<{a8}}, b8}};
    `check(r16, 16'h4834)
    r16 = {<<8{{<<{a8}}, b8}};
    `check(r16, 16'h3448)
    r16 = {<<4{{a8, b8}}};
    `check(r16, 16'h4321)
    r8 = {<<{{<<{a8}}}};
    `check(r8, 8'h12)

    if (!failed)
      $display("PASSED");
  end

endmodule
