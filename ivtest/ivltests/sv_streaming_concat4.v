// Check that a streaming concatenation can be the operand of a cast to a
// type of the same width, which makes it usable in any expression.

module test;

  bit failed = 1'b0;

  `define check(expr, exp) \
    if ((expr) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, got %0h, expected %0h", `__LINE__, \
               `"expr`", expr, exp); \
      failed = 1'b1; \
    end

  typedef logic [15:0] word_t;

  typedef struct packed {
    logic [7:0] hi;
    logic [7:0] lo;
  } pair_t;

  typedef enum logic [1:0] {
    E0 = 2'b00, E1 = 2'b01, E2 = 2'b10, E3 = 2'b11
  } enum_t;

  logic [31:0] r32;
  logic [23:0] r24;
  logic [15:0] r16;
  logic [7:0] r8;
  logic r1;
  pair_t p;
  enum_t e;

  logic [15:0] v16;
  logic [7:0] a8, b8;
  logic [1:0] v2;
  int i32;

  initial begin
    v16 = 16'habcd;
    a8 = 8'h12;
    b8 = 8'h34;

    // As the operand of an operator.
    r16 = word_t'({<<8{v16}}) + 16'd1;
    `check(r16, 16'hcdac)
    r16 = word_t'({>>{a8, b8}}) ^ word_t'({<<8{a8, b8}});
    `check(r16, 16'h2626)
    r1 = word_t'({<<8{v16}}) == 16'hcdab;
    `check(r1, 1'b1)
    r24 = {word_t'({<<4{v16}}), 8'h55};
    `check(r24, 24'hdcba55)
    r8 = (word_t'({<<8{v16}}) > 16'h8000) ? 8'd1 : 8'd2;
    `check(r8, 8'd1)

    // The result has the type of the cast. Here that is a signed type, so
    // the value is sign extended.
    i32 = 32'h000000ff;
    `check(int'({<<byte{i32}}), 32'shff000000)
    r1 = int'({<<byte{i32}}) < 0;
    `check(r1, 1'b1)
    r32 = shortint'({<<{a8, 8'h01}});
    `check(r32, 32'hffff8048)

    // Casts to a packed struct and to an enum.
    p = pair_t'({<<8{v16}});
    `check(p.hi, 8'hcd)
    `check(p.lo, 8'hab)
    v2 = 2'b01;
    e = enum_t'({<<{v2}});
    `check(e, E2)

    // As the argument of a system function.
    r32 = $signed(word_t'({<<8{v16}}));
    `check(r32, 32'hffffcdab)

    if (!failed)
      $display("PASSED");
  end

endmodule
