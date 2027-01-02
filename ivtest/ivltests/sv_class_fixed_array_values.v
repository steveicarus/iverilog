// Check whole-array value operations on non-static fixed size array class
// properties: copies, patterns, initializers, queries and array arguments.

module test;

  bit failed;

  `define check(expr, exp) \
    if ((expr) !== (exp)) begin \
      $display("FAILED(%0d): %s is %0d, expected %0d", `__LINE__, \
               `"expr`", expr, exp); \
      failed = 1'b1; \
    end

  `define check_str(expr, exp) \
    if ((expr) != exp) begin \
      $display("FAILED(%0d): got '%s', expected '%s'", `__LINE__, expr, exp); \
      failed = 1'b1; \
    end

  `define check_real(expr, exp) \
    if ((expr) != (exp)) begin \
      $display("FAILED(%0d): got %g, expected %g", `__LINE__, expr, exp); \
      failed = 1'b1; \
    end

  class H;
    int x;
  endclass

  class Init;
    int a[3] = '{4, 5, 6};
    int m[2][2] = '{'{1, 2}, '{3, 4}};
    logic [3:0] l[2] = '{4'b10xz, 4'b01zx};
    string s[2] = '{"ab", "cd"};
    real d[2] = '{1.5, 2.5};
    H h[2] = '{null, null};
  endclass

  class C;
    int a[3];
    int r[3:0];
    int m[2][3];
    int nz[-1:1];
    bit b[2];
    logic [3:0] l[2];
    real d[2];
    string s[2];
    H h[2];
  endclass

  class E;
    int r[0:3];
  endclass

  C c;
  E e;
  Init init;
  H h0, h1;

  function automatic int sum3(input int x[3]);
    int s;
    s = x[0] + x[1] + x[2];
    x[0] = 99;
    return s;
  endfunction

  function automatic int first_desc(input int x[2:0]);
    return x[2];
  endfunction

  task automatic fill_out(output int o[3]);
    o[0] = 11; o[1] = 22; o[2] = 33;
  endtask

  task automatic bump(inout int io[3]);
    io[0] = io[0] + 1;
    io[1] = io[1] + 1;
    io[2] = io[2] + 1;
  endtask

  task automatic set_m(output int o[2][3]);
    for (int i = 0; i < 2; i = i + 1)
      for (int j = 0; j < 3; j = j + 1)
        o[i][j] = 10 * i + j;
  endtask

  task automatic set_rs(output real ro[2], output string so[2]);
    ro[0] = 3.5; ro[1] = 4.5;
    so[0] = "hi"; so[1] = "there";
  endtask

  task automatic put_h(output H ho[2]);
    ho[0] = h0;
    ho[1] = null;
  endtask

  task automatic outer_fill(C c);
    fill_out(c.a);
  endtask

  int la[3];
  int lasc[3];
  int ldesc[3:0];
  int lup[0:3];
  int lm[2][3];
  bit lb[2];
  logic [3:0] ll[2];
  real ld[2];
  string ls[2];
  H lh[2];

  initial begin
    c = new;
    e = new;
    init = new;
    h0 = new; h0.x = 17;
    h1 = new; h1.x = 23;

    // Declaration initializers are whole-array patterns.
    `check(init.a[0], 4)
    `check(init.a[2], 6)
    `check(init.m[1][0], 3)
    `check(init.m[1][1], 4)
    `check(init.l[0], 4'b10xz)
    `check(init.l[1], 4'b01zx)
    `check_str(init.s[0], "ab")
    `check_str(init.s[1], "cd")
    `check_real(init.d[0], 1.5)
    `check_real(init.d[1], 2.5)
    `check(init.h[0] == null, 1'b1)
    `check(init.h[1] == null, 1'b1)

    // Assignment patterns, including nested, default and replication forms.
    c.a = '{1, 2, 3};
    `check(c.a[0], 1)
    `check(c.a[2], 3)
    c.a = '{c.a[2], c.a[0], c.a[1]};
    `check(c.a[0], 3)
    `check(c.a[1], 1)
    `check(c.a[2], 2)
    c.a = '{default: 5};
    `check(c.a[0], 5)
    `check(c.a[1], 5)
    `check(c.a[2], 5)
    c.a = '{3{7}};
    `check(c.a[0], 7)
    `check(c.a[1], 7)
    `check(c.a[2], 7)
    c.r = '{10, 20, 30, 40};
    `check(c.r[3], 10)
    `check(c.r[0], 40)
    c.m = '{'{1, 2, 3}, '{4, 5, 6}};
    `check(c.m[0][0], 1)
    `check(c.m[0][2], 3)
    `check(c.m[1][0], 4)
    `check(c.m[1][2], 6)
    c.nz = '{-1, 0, 1};
    `check(c.nz[-1], -1)
    `check(c.nz[0], 0)
    `check(c.nz[1], 1)
    c.b = '{1'b1, 1'b0};
    `check(c.b[0], 1'b1)
    `check(c.b[1], 1'b0)
    c.l = '{4'b10xz, 4'b01zx};
    `check(c.l[0], 4'b10xz)
    `check(c.l[1], 4'b01zx)
    c.d = '{1.5, 2.5};
    `check_real(c.d[0], 1.5)
    `check_real(c.d[1], 2.5)
    c.s = '{"ab", "cd"};
    `check_str(c.s[0], "ab")
    `check_str(c.s[1], "cd")
    c.h = '{h0, h1};
    `check(c.h[0] == h0, 1'b1)
    `check(c.h[1] == h1, 1'b1)
    c.h = '{c.h[1], null};
    `check(c.h[0] == h1, 1'b1)
    `check(c.h[1] == null, 1'b1)
    c.h = '{h0, h1};
    `check(c.h[0] == h0, 1'b1)
    `check(c.h[1] == h1, 1'b1)

    // Copies between properties, local arrays and reversed ranges.
    c.a = '{1, 2, 3};
    la = c.a;
    `check(la[0], 1)
    `check(la[2], 3)
    c.a = '{3, 1, 2};
    `check(c.a[0], 3)
    `check(c.a[1], 1)
    `check(c.a[2], 2)
    e.r = c.r;
    `check(e.r[0], 10)
    `check(e.r[3], 40)
    c.r = e.r;
    `check(c.r[3], 10)
    `check(c.r[0], 40)
    c.r = '{10, 20, 30, 40};
    ldesc = c.r;
    `check(ldesc[3], 10)
    `check(ldesc[0], 40)
    lup = c.r;
    `check(lup[0], 10)
    `check(lup[3], 40)
    c.m = '{'{1, 2, 3}, '{4, 5, 6}};
    lm = c.m;
    `check(lm[0][0], 1)
    `check(lm[1][2], 6)
    c.l = '{4'b10xz, 4'b01zx};
    ll = c.l;
    `check(ll[0], 4'b10xz)
    `check(ll[1], 4'b01zx)
    c.d = '{1.5, 2.5};
    ld = c.d;
    `check_real(ld[0], 1.5)
    `check_real(ld[1], 2.5)
    c.s = '{"ab", "cd"};
    ls = c.s;
    `check_str(ls[0], "ab")
    `check_str(ls[1], "cd")
    c.h = '{h0, h1};
    lh = c.h;
    `check(lh[0] == h0, 1'b1)
    `check(lh[1] == h1, 1'b1)
    c.h = lh;
    `check(c.h[0] == h0, 1'b1)
    `check(c.h[1] == h1, 1'b1)

    // Array query functions on whole properties match local arrays.
    `check($size(c.a), $size(lasc))
    `check($left(c.a), $left(lasc))
    `check($right(c.a), $right(lasc))
    `check($low(c.a), $low(lasc))
    `check($high(c.a), $high(lasc))
    `check($increment(c.a), $increment(lasc))
    `check($dimensions(c.a), $dimensions(lasc))
    `check($unpacked_dimensions(c.a), $unpacked_dimensions(lasc))
    `check($size(c.r), 4)
    `check($left(c.r), 3)
    `check($right(c.r), 0)
    `check($low(c.r), $low(ldesc))
    `check($high(c.r), $high(ldesc))
    `check($increment(c.r), $increment(ldesc))
    `check($size(c.m), $size(lm))
    `check($size(c.m, 1), 2)
    `check($size(c.m, 2), 3)
    `check($left(c.m, 2), 0)
    `check($right(c.m, 2), 2)
    `check($dimensions(c.m), $dimensions(lm))
    `check($unpacked_dimensions(c.m), $unpacked_dimensions(lm))
    `check($size(c.s), $size(ls))
    `check($left(c.s), $left(ls))
    `check($right(c.s), $right(ls))
    `check($increment(c.s), $increment(ls))
    `check($dimensions(c.s), $dimensions(ls))
    `check($unpacked_dimensions(c.s), $unpacked_dimensions(ls))
    `check($size(c.h), $size(lh))
    `check($dimensions(c.h), $dimensions(lh))
    `check($unpacked_dimensions(c.h), $unpacked_dimensions(lh))
    `check($size(c.b), $size(lb))
    `check($dimensions(c.b), $dimensions(lb))
    if (!$isunknown($size(c.a, 3)))
      begin $display("FAILED: out of range dimension"); failed = 1'b1; end
    if (!$isunknown($size(c.a, 0)))
      begin $display("FAILED: zero dimension"); failed = 1'b1; end

    // Whole arrays passed to and returned through subroutines.
    c.a = '{1, 2, 3};
    `check(sum3(c.a), 6)
    `check(c.a[0], 1)
    `check(first_desc(c.a), 1)
    fill_out(c.a);
    `check(c.a[0], 11)
    `check(c.a[1], 22)
    `check(c.a[2], 33)
    bump(c.a);
    `check(c.a[0], 12)
    `check(c.a[1], 23)
    `check(c.a[2], 34)
    set_m(c.m);
    `check(c.m[0][0], 0)
    `check(c.m[0][2], 2)
    `check(c.m[1][0], 10)
    `check(c.m[1][2], 12)
    set_rs(c.d, c.s);
    `check_real(c.d[0], 3.5)
    `check_real(c.d[1], 4.5)
    `check_str(c.s[0], "hi")
    `check_str(c.s[1], "there")
    put_h(c.h);
    `check(c.h[0] == h0, 1'b1)
    `check(c.h[1] == null, 1'b1)
    outer_fill(c);
    `check(c.a[0], 11)
    `check(c.a[1], 22)
    `check(c.a[2], 33)

    // The static property path and element accesses are unchanged.
    c.a[0] = 8;
    `check(c.a[0], 8)
    `check(c.h[0] == h0, 1'b1)
    `check(h0.x, 17)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
