// Check the places where a streaming concatenation can be the source of an
// assignment, and that the target of an assignment that is wider than the
// stream gets the stream left aligned and zero filled on the right (IEEE
// 1800-2017 section 11.4.14).

module sub(input [15:0] i, output [15:0] o);
  assign o = i;
endmodule

module test;

  bit failed = 1'b0;

  `define check(expr, exp) \
    if ((expr) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, got %0h, expected %0h", `__LINE__, \
               `"expr`", expr, exp); \
      failed = 1'b1; \
    end

  function logic [31:0] bswap(input logic [31:0] val);
    return {<<8{val}};
  endfunction

  function logic [15:0] ident(input logic [15:0] val = {<<8{16'h1234}});
    return val;
  endfunction

  task store(input logic [15:0] val, output logic [15:0] res);
    res = val;
  endtask

  // The stream is evaluated at compile time in these.
  localparam logic [31:0] P_SWAP = bswap(32'h11223344);
  localparam logic [7:0] P_REV = {<<{8'h35}};

  logic [31:0] r32;
  logic [15:0] r16;
  logic signed [15:0] s16;
  logic [7:0] r8, hi8, lo8;

  logic [7:0] a8;
  logic [15:0] v16;
  logic signed [3:0] s4;
  int a, b, c;
  int i32;

  // These are from the LRM.
  bit [96:1] y;
  bit [99:0] d;

  // Variable initializers and continuous assignments.
  logic [15:0] init16 = {<<8{16'hbeef}};
  logic [23:0] init24 = {>>{16'hbeef}};
  wire [15:0] w16 = {<<8{v16}};
  wire [23:0] w24;
  assign w24 = {<<4{v16}};

  // Input port connections.
  wire [15:0] p16;
  sub u16(.i({<<8{v16}}), .o(p16));

  initial begin
    a8 = 8'h12;
    v16 = 16'habcd;

    // The target has the width of the stream.
    r8 = {<<{a8}};
    `check(r8, 8'h48)

    // The target is wider than the stream.
    r16 = {<<{a8}};
    `check(r16, 16'h4800)
    r16 = {>>{a8}};
    `check(r16, 16'h1200)
    i32 = {<<4{6'b11_0101}};
    `check(i32, 32'h5c000000)

    // The sign of an operand or of the target does not change that.
    s4 = -4'sd2;
    r8 = {>>{s4}};
    `check(r8, 8'he0)
    r8 = {<<{s4}};
    `check(r8, 8'h70)
    s16 = {>>{8'hff}};
    `check(s16, 16'shff00)

    a = 1;
    b = 2;
    c = 3;
    y = {>>{a, b, c}};
    `check(y, 96'h00000001_00000002_00000003)
    d = {>>{a, b, c}};
    `check(d, 100'h00000001_00000002_00000003_0)

    // Part selects and concatenations as the target.
    r16 = 16'h0000;
    r16[11:4] = {<<{a8}};
    `check(r16, 16'h0480)
    r16 = 16'h000f;
    r16[15:4] = {<<{a8}};
    `check(r16, 16'h480f)
    {hi8, lo8} = {<<8{v16}};
    `check(hi8, 8'hcd)
    `check(lo8, 8'hab)
    {hi8, lo8} = {>>{4'hf}};
    `check(hi8, 8'hf0)
    `check(lo8, 8'h00)

    // Nonblocking assignment.
    r16 <= {<<8{v16}};
    r32 <= {<<8{v16}};
    #1;
    `check(r16, 16'hcdab)
    `check(r32, 32'hcdab0000)

    // Function and task arguments, default values and return values.
    r32 = bswap(32'h11223344);
    `check(r32, 32'h44332211)
    r16 = ident({<<8{v16}});
    `check(r16, 16'hcdab)
    r16 = ident();
    `check(r16, 16'h3412)
    store({<<4{v16}}, r16);
    `check(r16, 16'hdcba)

    `check(P_SWAP, 32'h44332211)
    `check(P_REV, 8'hac)

    `check(init16, 16'hefbe)
    `check(init24, 24'hbeef00)

    // Continuous assignments and ports follow their operands.
    `check(w16, 16'hcdab)
    `check(w24, 24'hdcba00)
    `check(p16, 16'hcdab)
    v16 = 16'h1234;
    a8 = 8'h01;
    #1;
    `check(w16, 16'h3412)
    `check(w24, 24'h432100)
    `check(p16, 16'h3412)

    if (!failed)
      $display("PASSED");
  end

endmodule
