// GitHub issue #1560: Read and write the members of a class property that is
// a packed struct, or a packed array of packed structs.

module test;

  typedef enum logic [1:0] { RED = 1, GREEN = 2, BLUE = 3 } color_t;

  typedef struct packed {
    logic [7:0] x;
    logic [7:0] y;
  } point_t;

  typedef struct packed {
    logic [3:0] hi;
    logic [0:3] lo;
  } pair_t;

  typedef struct packed {
    pair_t [1:0] pairs;       // [33:18]
    pair_t pair;              // [17:10]
    logic signed [3:0] num;   // [9:6]
    logic [1:0][1:0] vect;    // [5:2]
    color_t color;            // [1:0]
  } nest_t;

  typedef union packed {
    point_t p;
    logic [15:0] w;
  } word_t;

  typedef struct packed {
    bit [7:0] x;
    bit [7:0] y;
  } bits_t;

  class C;
    point_t pt;
    nest_t n;
    word_t u;
    bits_t b;
    point_t [2:0] pa;
    point_t [0:2] pu;
    point_t ua[2:1];
    static point_t sp;
    static point_t sa[2];

    function void set_pt(logic [7:0] x, logic [7:0] y);
      pt.x = x;
      this.pt.y = y;
    endfunction

    function logic [15:0] swap_pt;
      return {pt.y, this.pt.x};
    endfunction
  endclass

  class D extends C;
    C obj;
    static C sobj;

    function void set_obj(logic [7:0] x);
      obj.pt.x = x;
      pt.x = ~x;
    endfunction
  endclass

  C c, c2;
  D d;
  pair_t pair;
  color_t color;
  logic [7:0] v;
  integer i;
  bit failed;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): val=%h, expected %h", `__LINE__, val, exp); \
      failed = 1; \
    end

  task automatic get(output logic [7:0] val);
    val = 8'h5a;
  endtask

  initial begin
    c = new;
    c2 = new;
    d = new;

    c.pt = '0;
    c.pt.x = 8'hbb;
    `check(c.pt, 16'hbb00)
    c.pt.y = 8'hcc;
    `check(c.pt, 16'hbbcc)
    `check(c.pt.x, 8'hbb)
    `check(c.pt.y, 8'hcc)
    `check($bits(c.pt.x), 8)

    // In methods, and through a handle
    c.set_pt(8'h12, 8'h34);
    `check(c.pt, 16'h1234)
    `check(c.swap_pt(), 16'h3412)
    d.obj = c;
    d.pt = '0;
    d.set_obj(8'h56);
    `check(c.pt, 16'h5634)
    `check(d.pt, 16'ha900)
    d.obj.pt.y = 8'h78;
    `check(c.pt, 16'h5678)

    // Selects of a member
    c.pt = '0;
    c.pt.x[7:4] = 4'ha;
    c.pt.y[0] = 1'b1;
    c.pt.y[4 +: 2] = 2'b11;
    `check(c.pt, 16'ha031)
    `check(c.pt.x[7:4], 4'ha)
    `check(c.pt.y[5 -: 2], 2'b11)

    // Nested structs, arrays in the struct, signed and enum members
    c.n = '0;
    c.n.pairs[1] = 8'h12;
    c.n.pairs[0].hi = 4'h3;
    c.n.pairs[0].lo = 4'h4;
    c.n.pair = '{hi: 4'h5, lo: 4'h6};
    c.n.num = -2;
    c.n.vect[1] = 2'b11;
    c.n.vect[0][1] = 1'b1;
    c.n.color = BLUE;
    `check(c.n, {24'h123456, 4'he, 4'b1110, 2'd3})
    c.n.pairs[0] = 8'hff;
    `check(c.n.pairs, 16'h12ff)
    `check(c.n.pairs[1].lo, 4'h2)
    `check(c.n.pair.lo[0:1], 2'b01)
    `check(c.n.vect[0][1], 1'b1)
    i = c.n.num;
    `check(i, -2)
    pair = c.n.pair;
    `check(pair.hi, 4'h5)
    color = c.n.color;
    `check(color, BLUE)

    // Packed union and 2-state members
    c.u.w = 16'h1234;
    c.u.p.y = 8'h56;
    `check(c.u.w, 16'h1256)
    `check(c.u.p.x, 8'h12)
    c.b.x = 8'b1x1z0101;
    c.b.y = 8'h00;
    `check(c.b, 16'ha500)

    // Packed arrays of structs, also with a variable index
    c.pa = '0;
    c.pu = '0;
    c.pa[1].x = 8'h11;
    c.pa[2].y[3:0] = 4'h2;
    `check(c.pa, 48'h000211000000)
    for (i = 0; i < 3; i = i + 1) begin
      c.pa[i].y = i + 1;
      c.pu[i].x = i + 1;
    end
    `check(c.pa, 48'h000311020001)
    `check(c.pu, 48'h010002000300)
    i = 1;
    `check(c.pa[i].x, 8'h11)
    `check(c.pu[i].x, 8'h02)

    // An index that is undefined or out of range
    i = 3;
    c.pa[i].x = 8'hff;
    `check(c.pa[i].x, 8'hxx)
    i = -1;
    c.pa[i].y = 8'hff;
    `check(c.pa[i].y, 8'hxx)
    i = 'x;
    c.pa[i].x = 8'hff;
    `check(c.pa[i].x, 8'hxx)
    `check(c.pa, 48'h000311020001)

    // Read a member of an element of an unpacked array
    c.ua[1] = 16'h1122;
    c.ua[2] = 16'h3344;
    i = 1;
    `check(c.ua[2].x, 8'h33)
    `check(c.ua[i].y, 8'h22)

    // Static properties
    C::sp = 16'h1111;
    c.sp.x = 8'h22;
    `check(C::sp, 16'h2211)
    `check(c.sp.y, 8'h11)
    c.sa[0] = 16'h0000;
    c.sa[1] = 16'h0000;
    c.sa[1].x = 8'h33;
    i = 0;
    c.sa[i].y = 8'h44;
    `check(c.sa[0], 16'h0044)
    `check(c.sa[1], 16'h3300)
    `check(c.sa[1].x, 8'h33)

    // Static property that is an object
    D::sobj = c;
    d.sobj.b = 16'h1234;
    d.sobj.pt.y = 8'h99;
    `check(c.b, 16'h1234)
    `check(c.pt.y, 8'h99)

    // Compound assignments, concatenations and arguments
    c.pt = 16'h1000;
    c.pt.x += 5;
    c.pt.y -= 1;
    c.pt.x++;
    c.pt.y ^= 8'h0f;
    `check(c.pt, 16'h16f0)
    {c.pt.y, v, c.pt.x} = 24'h123456;
    `check(c.pt, 16'h5612)
    `check(v, 8'h34)
    get(c.pt.y);
    `check(c.pt, 16'h565a)

    // Another object is not changed
    c2.pt = c.pt;
    c2.pt.x = 8'h00;
    `check(c.pt, 16'h565a)
    `check(c2.pt, 16'h005a)

    if (!failed) $display("PASSED");
  end

endmodule
