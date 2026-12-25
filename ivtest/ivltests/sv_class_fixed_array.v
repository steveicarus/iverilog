// Check fixed size array properties of a class (GitHub issue #1543). All
// elements of such an array used to share one storage slot, and reading an
// element of a string or real array stopped vvp with an assertion.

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

  class C;
    int first;
    int i[3];
    int r[5:6];
    int n[-1:1];
    int m[2][3];
    byte b[3];
    bit [4:0] u;
    bit signed [4:0] sb[3];
    logic [3:0] l[3];
    logic [99:0] w[2];
    real d[3];
    string s[3];
    string s2[2][2];
    H h[2];
    int last;

    function void fill();
      foreach (i[k]) i[k] = 10 * (k + 1);
      this.s[1] = "this";
    endfunction

    function int len(int idx);
      return s[idx].len();
    endfunction
  endclass

  class D extends C;
    int i2[2];
  endclass

  task get(output int o);
    o = 77;
  endtask

  C c, k;
  D e;
  int idx;
  string str;

  initial begin
    c = new;

    // Elements that are not written yet have the default value.
    `check(c.i[1], 0)
    `check(c.sb[2], 0)
    `check(c.l[0], 4'bxxxx)
    `check_real(c.d[1], 0.0)
    `check_str(c.s[2], "")

    // Each element has its own storage.
    c.first = 1;
    c.last = 2;
    c.i[0] = 5; c.i[1] = 6; c.i[2] = 7;
    `check(c.i[0], 5)
    `check(c.i[1], 6)
    `check(c.i[2], 7)
    c.r[5] = 17; c.r[6] = 23;
    `check(c.r[5], 17)
    `check(c.r[6], 23)
    c.n[-1] = 1; c.n[0] = 2; c.n[1] = 3;
    `check(c.n[-1], 1)
    `check(c.n[0], 2)
    `check(c.n[1], 3)
    for (int x = 0; x < 2; x = x + 1)
      for (int y = 0; y < 3; y = y + 1)
        c.m[x][y] = 10 * x + y;
    `check(c.m[0][2], 2)
    `check(c.m[1][0], 10)
    `check(c.m[1][2], 12)
    c.b[0] = -1; c.b[2] = 9;
    `check(c.b[0], -1)
    `check(c.b[1], 0)
    `check(c.b[2], 9)
    c.sb[0] = -3;
    `check(c.sb[0], -3)
    `check(c.sb[1], 0)
    c.l[1] = 4'b10xz;
    `check(c.l[1], 4'b10xz)
    `check(c.l[2], 4'bxxxx)
    c.w[0] = 1; c.w[1] = {4'hf, 96'h5};
    `check(c.w[0], 100'h1)
    `check(c.w[1], {4'hf, 96'h5})
    c.d[0] = 0.5; c.d[2] = 2.5;
    `check_real(c.d[0], 0.5)
    `check_real(c.d[1], 0.0)
    `check_real(c.d[2], 2.5)
    c.s[0] = "a"; c.s[1] = "bb"; c.s[2] = {c.s[0], c.s[1]};
    `check_str(c.s[0], "a")
    `check_str(c.s[1], "bb")
    `check_str(c.s[2], "abb")
    c.s2[0][1] = "x"; c.s2[1][0] = "y";
    `check_str(c.s2[0][1], "x")
    `check_str(c.s2[1][0], "y")
    `check_str(c.s2[1][1], "")
    `check(c.first, 1)
    `check(c.last, 2)

    // String methods use the selected element.
    idx = 2;
    `check(c.s[0].len(), 1)
    `check(c.s[idx].len(), 3)
    `check(c.len(1), 2)
    str = c.s[1].toupper();
    `check_str(str, "BB")

    // Compound assignments, a swap and a task output.
    idx = 1;
    c.i[idx] += 10;
    c.i[2] -= 1;
    c.d[2] *= 2.0;
    `check(c.i[0], 5)
    `check(c.i[1], 16)
    `check(c.i[2], 6)
    `check_real(c.d[2], 5.0)
    {c.i[0], c.i[1]} = {c.i[1], c.i[0]};
    `check(c.i[0], 16)
    `check(c.i[1], 5)
    get(c.i[2]);
    `check(c.i[1], 5)
    `check(c.i[2], 77)

    // An index that is out of range reads the default and writes nothing.
    idx = 3;
    c.i[idx] = 99;
    c.s[idx] = "bad";
    `check_str(c.s[idx], "")
    `check(c.i[0], 16)
    `check(c.i[2], 77)
    `check(c.first, 1)
    `check(c.last, 2)

    // Methods, and a derived class.
    e = new;
    e.fill();
    e.i2[1] = 4;
    `check(e.i[0], 10)
    `check(e.i[2], 30)
    `check_str(e.s[1], "this")
    `check(e.i2[0], 0)
    `check(e.i2[1], 4)
    `check(c.i[0], 16)

    // A copy of the object has its own arrays, but shares the handles.
    c.h[1] = new;
    k = new c;
    c.i[0] = 1;
    c.s[0] = "new";
    `check(k.i[0], 16)
    `check(k.i[2], 77)
    `check_str(k.s[0], "a")
    `check(k.h[0] == null, 1'b1)
    `check(k.h[1] == c.h[1], 1'b1)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
