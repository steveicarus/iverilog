// Check streaming concatenations and 2-state types. A stream with 4-state
// operands is a 4-state stream, and its x and z bits become 0 when it is
// assigned or cast to a 2-state type.

module test;

  bit failed = 1'b0;

  `define check(expr, exp) \
    if ((expr) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, got %0h, expected %0h", `__LINE__, \
               `"expr`", expr, exp); \
      failed = 1'b1; \
    end

  typedef bit [7:0] bbyte_t;

  logic [7:0] l8;
  logic [7:0] r8;
  logic [15:0] r16;
  bit [7:0] b8;
  bit [15:0] b16;
  byte by;
  int i32;

  initial begin
    l8 = 8'b1x0z_0011;

    b8 = {<<{l8}};
    `check(b8, 8'b1100_0001)
    b8 = {>>{l8}};
    `check(b8, 8'b1000_0011)

    // The zero fill of a wider target is the same.
    b16 = {<<{l8}};
    `check(b16, 16'hc100)
    i32 = {>>{l8}};
    `check(i32, 32'h83000000)

    r8 = bbyte_t'({<<{l8}});
    `check(r8, 8'b1100_0001)
    r16 = {bbyte_t'({>>{l8}}), 8'hff};
    `check(r16, 16'h83ff)

    // A 4-state target keeps the bits as they are.
    r8 = {<<{l8}};
    `check(r8, 8'b1100_z0x1)

    // 2-state operands
    by = 8'h12;
    b8 = 8'h34;
    r16 = {<<{by, b8}};
    `check(r16, 16'h2c48)
    b16 = {<<8{by, b8}};
    `check(b16, 16'h3412)

    if (!failed)
      $display("PASSED");
  end

endmodule
