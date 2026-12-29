// Check that a select of a packed array that is a member of a packed struct
// reads and writes the selected elements, and nothing else.

module test;

  typedef struct packed {
    logic [3:0] hi;
    logic [3:0] lo;
  } pair_t;

  typedef logic [3:0] nibble_t;
  typedef logic signed [3:0] signed_t;
  typedef enum logic [1:0] { RED = 1, GREEN = 2, BLUE = 3 } color_t;

  typedef struct packed {
    logic [7:0] a;
    pair_t [2:0] p;
    logic [7:0] z;
  } desc_t;

  typedef struct packed {
    logic [7:0] a;
    pair_t [3:5] p;
    logic [7:0] z;
  } asc_t;

  typedef struct packed {
    logic [3:0] a;
    pair_t [1:0][2:0] p;
    logic [3:0] z;
  } multi_t;

  typedef struct packed {
    nibble_t [1:0] n;
    signed_t [1:0] s;
    color_t [3:0] c;
  } mixed_t;

  typedef struct packed {
    logic [3:0] a;
    logic [0:7] v;
    logic [3:0] z;
  } vect_t;

  desc_t d;
  desc_t [1:0] da;
  asc_t s;
  multi_t m;
  mixed_t x;
  vect_t v;

  pair_t pair;
  color_t color;
  logic [7:0] b;
  integer i;
  reg failed = 1'b0;

  localparam desc_t PD = 40'haa112233bb;
  localparam mixed_t PX = 24'h1234f6;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): val=%h, expected %h", `__LINE__, val, exp); \
      failed = 1'b1; \
    end

  initial begin
    // Write one element
    d = '1;
    d.p[0] = 8'h12;
    `check(d, 40'hffffff12ff)
    d.p[2] = 8'h34;
    `check(d, 40'hff34ff12ff)
    pair = 8'h56;
    d.p[1] = pair;
    `check(d, 40'hff345612ff)
    d.p[1] = '{hi: 4'h7, lo: 4'h8};
    `check(d, 40'hff347812ff)
    d.p[1].lo = 4'h9;
    `check(d, 40'hff347912ff)

    s = '1;
    s.p[3] = 8'h12;
    s.p[5] = 8'h34;
    `check(s, 40'hff12ff34ff)

    da = '1;
    da[0].p[1] = 8'h12;
    da[1].p[0] = 8'h34;
    `check(da, 80'hffffff34ff_ffff12ffff)

    x = '1;
    x.n[0] = 4'h1;
    x.s[1] = 4'h2;
    x.c[1] = GREEN;
    `check(x, 24'hf12ffb)

    // Read one element
    d = 40'haa112233bb;
    `check(d.p[0], 8'h33)
    `check(d.p[2], 8'h11)
    x = 24'h00a0f6;
    i = x.s[1];
    `check(i, -6)
    color = x.c[0];
    `check(color, GREEN)
    color = PX.c[1];
    `check(color, RED)

    // Write some of the elements
    d = '1;
    d.p[1:0] = 16'h1234;
    `check(d, 40'hffff1234ff)
    d.p[2 -: 2] = 16'h5678;
    `check(d, 40'hff567834ff)
    d.p[0 +: 2] = 16'h9abc;
    `check(d, 40'hff569abcff)
    s = '1;
    s.p[3:4] = 16'h1234;
    `check(s, 40'hff1234ffff)
    s.p[4 +: 2] = 16'h5678;
    `check(s, 40'hff125678ff)
    s.p[4 -: 2] = 16'h9abc;
    `check(s, 40'hff9abc78ff)

    // Read some of the elements
    d = 40'haa112233bb;
    `check(d.p[1:0], 16'h2233)
    `check(d.p[2 -: 2], 16'h1122)
    `check(d.p[0 +: 2], 16'h2233)
    `check(PD.p[2:1], 16'h1122)
    s = 40'haa112233bb;
    `check(s.p[3:4], 16'h1122)
    `check(s.p[4 +: 2], 16'h2233)
    `check(s.p[4 -: 2], 16'h1122)

    // More than one dimension
    m = '1;
    m.p[0][1] = 8'h12;
    m.p[1][0] = 8'h34;
    `check(m, 56'hfffff34ff12fff)
    m.p[1] = 24'h123456;
    `check(m, 56'hf123456ff12fff)
    m.p[0][1:0] = 16'h789a;
    `check(m, 56'hf123456ff789af)
    `check(m.p[1], 24'h123456)
    `check(m.p[1][2:1], 16'h1234)
    `check(m.p[1:0], 48'h123456ff789a)

    // An element that is out of range
    d = '1;
    d.p[3] = 8'h00;
    d.p[-1] = 8'h00;
    `check(d, 40'hffffffffff)
    `check(d.p[3], 8'hxx)

    // Other assignments
    d = 40'h0102030405;
    d.p[1] += 8'h10;
    d.p[0]++;
    `check(d, 40'h0102130505)
    {d.p[2], b, d.p[0]} = 24'h123456;
    `check(d, 40'h0112135605)
    `check(b, 8'h34)
    d.p[1] <= 8'h78;
    #1 `check(d, 40'h0112785605)
    force d.p[1] = 8'h9a;
    `check(d, 40'h01129a5605)
    release d.p[1];

    // An indexed part select of a vector with an ascending range
    v = '1;
    v.v[1 +: 3] = 3'b010;
    `check(v, 16'hfaff)
    v.v[6 -: 2] = 2'b01;
    `check(v, 16'hfabf)
    v = 16'h0650;
    `check(v.v[1 +: 3], 3'b110)
    `check(v.v[7 -: 4], 4'h5)

    if (!failed) $display("PASSED");
  end

endmodule
