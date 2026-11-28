// Check the slice size and the operands of streaming concatenations: slice
// sizes given as a type or a constant expression, operands of different
// kinds and widths, signed operands and x/z bits.

module test;

  bit failed = 1'b0;

  `define check(expr, exp) \
    if ((expr) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, got %0h, expected %0h", `__LINE__, \
               `"expr`", expr, exp); \
      failed = 1'b1; \
    end

  typedef logic [3:0] nibble_t;

  typedef struct packed {
    logic [7:0] hi;
    logic [7:0] lo;
  } pair_t;

  localparam N = 4;

  logic [63:0] r64;
  logic [31:0] r32;
  logic [23:0] r24;
  logic [15:0] r16;
  logic [7:0] r8;
  logic [5:0] r6;
  logic [3:0] r4;

  logic [15:0] v16;
  logic [11:0] b12;
  logic [3:0] a4;
  logic [5:0] l6;
  logic signed [3:0] s4;
  byte by;
  shortint si;
  int i32;
  longint li;
  integer ig;
  pair_t p;
  logic [3:0][7:0] pa;
  logic [7:0] mem [0:3];
  int idx;
  logic [8:1] off;
  logic [0:7] be;
  logic [3:0] x4, y4;
  int calls;

  function logic [3:0] count(input logic [3:0] val);
    begin
      calls = calls + 1;
      count = val;
    end
  endfunction

  initial begin
    v16 = 16'habcd;
    i32 = 32'h12345678;
    li = 64'h0123456789abcdef;

    // The slice size is the width of a type.
    r16 = {<<nibble_t{v16}};
    `check(r16, 16'hdcba)
    r32 = {<<shortint{i32}};
    `check(r32, 32'h56781234)
    r32 = {<<pair_t{i32}};
    `check(r32, 32'h56781234)
    r64 = {<<int{li}};
    `check(r64, 64'h89abcdef01234567)
    r64 = {<<byte{li}};
    `check(r64, 64'hefcdab8967452301)
    r16 = {<<bit{v16}};
    `check(r16, 16'hb3d5)

    // The slice size is a constant expression.
    r16 = {<<N{v16}};
    `check(r16, 16'hdcba)
    r16 = {<<(N * 2){v16}};
    `check(r16, 16'hcdab)
    r16 = {<<N + 4{v16}};
    `check(r16, 16'hcdab)
    r16 = {<<$bits(by){v16}};
    `check(r16, 16'hcdab)

    // Slice sizes that do not divide the stream. With 12 bits the slices
    // are bcd and a. With 5 bits they are 01101, 11110, 01010 and 1.
    r16 = {<<12{v16}};
    `check(r16, 16'hbcda)
    r16 = {<<5{v16}};
    `check(r16, 16'b01101_11110_01010_1)

    // Operands of different widths and types.
    a4 = 4'ha;
    b12 = 12'h5c3;
    r16 = {<<8{a4, b12}};
    `check(r16, 16'hc3a5)

    by = 8'h5a;
    si = 16'h1234;
    r24 = {<<8{by, si}};
    `check(r24, 24'h34125a)
    r24 = {<<byte{si, by}};
    `check(r24, 24'h5a3412)

    ig = 32'hdeadbeef;
    r32 = {<<byte{ig}};
    `check(r32, 32'hefbeadde)

    // Packed structs, packed arrays and selects of them.
    p = 16'habcd;
    r16 = {<<8{p}};
    `check(r16, 16'hcdab)
    r8 = {<<4{p.hi}};
    `check(r8, 8'hba)
    r16 = {<<8{p.lo, p.hi}};
    `check(r16, 16'habcd)

    pa = 32'h12345678;
    r32 = {<<8{pa}};
    `check(r32, 32'h78563412)
    r16 = {<<8{pa[2], pa[0]}};
    `check(r16, 16'h7834)
    r8 = {<<4{pa[1]}};
    `check(r8, 8'h65)

    r8 = {<<4{v16[11:4]}};
    `check(r8, 8'hcb)
    r8 = {<<4{v16[4+:8]}};
    `check(r8, 8'hcb)
    r4 = {<<{v16[3:0]}};
    `check(r4, 4'b1011)

    // The declared range of a vector does not matter, the left-most bit
    // comes first.
    off = 8'h12;
    r8 = {<<4{off}};
    `check(r8, 8'h21)
    r4 = {<<{off[4:1]}};
    `check(r4, 4'b0100)
    be = 8'h12;
    r8 = {<<4{be}};
    `check(r8, 8'h21)
    r4 = {<<{be[0:3]}};
    `check(r4, 4'b1000)
    r8 = {<<{be}};
    `check(r8, 8'h48)

    // Words of an array.
    mem[1] = 8'ha6;
    r8 = {<<4{mem[1]}};
    `check(r8, 8'h6a)
    idx = 1;
    r8 = {<<{mem[idx]}};
    `check(r8, 8'h65)

    // An expression is an operand as long as it stays in one slice.
    r16 = {<<8{by + 8'd1, by}};
    `check(r16, 16'h5a5b)
    r8 = {>>{by ^ 8'hff}};
    `check(r8, 8'ha5)

    // A function call is called once, also in a concatenation or in a
    // replication. A replication that is not of plain operands stays in
    // one piece.
    x4 = 4'b0011;
    y4 = 4'b0101;
    calls = 0;
    r8 = {<<8{{count(x4), y4}}};
    `check(r8, 8'h35)
    `check(calls, 1)
    calls = 0;
    r8 = {<<4{{count(x4), y4}}};
    `check(r8, 8'h53)
    `check(calls, 1)
    calls = 0;
    r16 = {<<16{{count(x4), y4}}};
    `check(r16, 16'h3500)
    `check(calls, 1)
    calls = 0;
    r8 = {<<8{{2{count(x4)}}}};
    `check(r8, 8'h33)
    `check(calls, 1)
    calls = 0;
    r16 = {<<8{{2{count(x4)}}, 8'h12}};
    `check(r16, 16'h1233)
    `check(calls, 1)
    calls = 0;
    r16 = {>>{{2{count(x4)}}, y4}};
    `check(r16, 16'h3350)
    `check(calls, 1)
    r16 = {<<4{{2{x4, y4}}}};
    `check(r16, 16'h5353)

    // A signed operand is just its bits.
    s4 = -4'sd2;
    r4 = {<<{s4}};
    `check(r4, 4'b0111)
    r4 = {>>{s4}};
    `check(r4, 4'b1110)

    // x and z bits stay x and z.
    r4 = {<<{4'b1x0z}};
    `check(r4, 4'bz0x1)
    l6 = 6'b1x_z0_01;
    r6 = {<<2{l6}};
    `check(r6, 6'b01_z0_1x)
    r6 = {>>{l6}};
    `check(r6, 6'b1x_z0_01)

    if (!failed)
      $display("PASSED");
  end

endmodule
