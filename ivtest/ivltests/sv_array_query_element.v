// Check array query functions on elements, selects, dynamic arrays and
// class properties. These must use the type of the selected expression.

module test;

  bit failed = 1'b0;

  `define check(expr, exp) \
    if ((expr) !== (exp)) begin \
      $display("FAILED(%0d): %s is %0d, expected %0d", `__LINE__, \
               `"expr`", expr, exp); \
      failed = 1'b1; \
    end

  bit [1:0] a[10];
  bit signed [7:3] b[2:5];
  logic [2:0][0:5] m[4];
  logic [7:0] v;
  logic [2:0][0:5] mp;
  logic [1:0][3:0][0:5] m3;
  int idx = 1;

  int iq[$];
  int id[];
  logic [3:0][7:0] pq[$];
  string sv;
  string sq[$];
  string sd[];

  class C;
    int x;
    logic [7:0] v;
    bit [1:0] a[10];
    int q[$];
    int d[];
    string s;
    string sq[$];
  endclass

  localparam integer P_SIZE_A0 = $size(a[0]);
  localparam integer P_DIM_PART = $dimensions(v[6:3]);
  localparam integer P_DIM_ELEM = $dimensions(a[0]);
  localparam integer P_UNPACK_ELEM = $unpacked_dimensions(a[0]);

  C c;

  initial begin
    c = new;
    iq.push_back(1);
    id = new[2];
    sd = new[2];
    pq.push_back(1);
    c.q.push_back(1);
    c.d = new[2];
    c.s = "xy";
    c.sq.push_back("xyz");

    // Whole static array controls.
    `check($size(a), 10)
    `check($left(a), 0)
    `check($right(a), 9)
    `check($dimensions(a), 2)
    `check($unpacked_dimensions(a), 1)
    `check($dimensions(m), 3)
    `check($unpacked_dimensions(m), 1)

    // Elements of a static unpacked array.
    `check(P_SIZE_A0, 2)
    `check(P_DIM_ELEM, 1)
    `check(P_UNPACK_ELEM, 0)
    `check($size(a[0]), 2)
    `check($left(a[0]), 1)
    `check($right(a[0]), 0)
    `check($high(a[0]), 1)
    `check($low(a[0]), 0)
    `check($increment(a[0]), 1)
    `check($dimensions(a[0]), 1)
    `check($unpacked_dimensions(a[0]), 0)
    `check($size(a[0], 2), 'x)
    `check($size(a[idx]), 2)
    `check($left(a[idx]), 1)
    `check($dimensions(a[idx]), 1)

    // Descending, non-zero-based element range.
    `check($size(b[2]), 5)
    `check($left(b[2]), 7)
    `check($right(b[2]), 3)
    `check($high(b[2]), 7)
    `check($low(b[2]), 3)
    `check($increment(b[2]), 1)
    `check($dimensions(b[2]), 1)
    `check($unpacked_dimensions(b[2]), 0)

    // Element with multiple packed dimensions.
    `check($size(m[0]), 3)
    `check($size(m[0], 2), 6)
    `check($left(m[0]), 2)
    `check($right(m[0]), 0)
    `check($increment(m[0]), 1)
    `check($left(m[0], 2), 0)
    `check($right(m[0], 2), 5)
    `check($increment(m[0], 2), -1)
    `check($dimensions(m[0]), 2)
    `check($unpacked_dimensions(m[0]), 0)

    // Selections of a static array element and packed vectors.
    `check($size(a[0][1]), 1)
    `check($dimensions(a[0][1]), 1)
    `check($unpacked_dimensions(a[0][1]), 0)
    `check($size(a[0][1:0]), 2)
    `check($left(a[0][1:0]), 1)
    `check($dimensions(a[0][1:0]), 1)
    `check($unpacked_dimensions(a[0][1:0]), 0)
    `check(P_DIM_PART, 1)
    `check($dimensions(v[6:3]), 1)
    `check($unpacked_dimensions(v[6:3]), 0)
    `check($dimensions(v[1]), 1)
    `check($dimensions(v[idx]), 1)
    `check($dimensions(mp[1]), 1)
    `check($dimensions(m3[1]), 2)

    // Queue and dynamic array dimensions and elements.
    `check($dimensions(iq), 2)
    `check($unpacked_dimensions(iq), 1)
    `check($dimensions(id), 2)
    `check($unpacked_dimensions(id), 1)
    `check($dimensions(pq), 3)
    `check($unpacked_dimensions(pq), 1)
    `check($dimensions(iq[0]), 1)
    `check($unpacked_dimensions(iq[0]), 0)
    `check($dimensions(pq[0]), 2)
    `check($unpacked_dimensions(pq[0]), 0)
    `check($dimensions(sv), 1)
    `check($unpacked_dimensions(sv), 0)
    `check($dimensions(sv[1]), 1)
    `check($unpacked_dimensions(sv[1]), 0)
    `check($dimensions(sq), 2)
    `check($unpacked_dimensions(sq), 1)
    `check($dimensions(sd), 2)
    `check($unpacked_dimensions(sd), 1)
    `check($dimensions(sq[0]), 1)
    `check($unpacked_dimensions(sq[0]), 0)
    `check($dimensions(sd[0]), 1)
    `check($unpacked_dimensions(sd[0]), 0)

    // Class property values and elements.
    `check($size(c.x), 32)
    `check($left(c.x), 31)
    `check($right(c.x), 0)
    `check($high(c.x), 31)
    `check($low(c.x), 0)
    `check($increment(c.x), 1)
    `check($dimensions(c.x), 1)
    `check($unpacked_dimensions(c.x), 0)
    `check($size(c.v), 8)
    `check($left(c.v), 7)
    `check($dimensions(c.v), 1)
    `check($size(c.a[0]), 2)
    `check($left(c.a[0]), 1)
    `check($dimensions(c.a[0]), 1)
    `check($unpacked_dimensions(c.a[0]), 0)
    `check($dimensions(c.q), 2)
    `check($unpacked_dimensions(c.q), 1)
    `check($size(c.q[0]), 32)
    `check($dimensions(c.q[0]), 1)
    `check($unpacked_dimensions(c.q[0]), 0)
    `check($dimensions(c.d), 2)
    `check($unpacked_dimensions(c.d), 1)
    `check($size(c.d[0]), 32)
    `check($dimensions(c.d[0]), 1)
    `check($dimensions(c.s), 1)
    `check($unpacked_dimensions(c.s), 0)
    `check($dimensions(c.sq), 2)
    `check($unpacked_dimensions(c.sq), 1)
    `check($dimensions(c.sq[0]), 1)
    `check($unpacked_dimensions(c.sq[0]), 0)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
