// Check output and inout arguments of functions (gh issue #1861).

module test;

  class Base;
    int k;
    virtual function int get(output int o, inout int io);
      o = 1;
      io = io + 1;
      return 10;
    endfunction
    function int put(output int o);
      o = k;
      return k + 1;
    endfunction
  endclass

  class Derived extends Base;
    virtual function int get(output int o, inout int io);
      o = 2;
      io = io + 2;
      return 20;
    endfunction
  endclass

  function void set5(inout int x);
    x = x + 5;
  endfunction

  function automatic int ext(input logic signed [7:0] a,
                             output logic signed [7:0] s,
                             output logic [15:0] w,
                             inout logic [3:0] c);
    s = a;
    w = 16'hABCD;
    c = c + 1;
    return 1;
  endfunction

  // A static function.
  function int stat(output int o);
    o = 42;
    return 7;
  endfunction

  function automatic int fact(input int n, output int calls);
    int sub;
    if (n <= 1) begin
      calls = 1;
      return 1;
    end
    fact = n * fact(n - 1, sub);
    calls = sub + 1;
  endfunction

  function automatic real rf(output real r, output string s);
    r = 2.5;
    s = "hi";
    return 1.0;
  endfunction

  function automatic int qf(output int q[$], output Base b);
    q = '{1, 2, 3};
    b = new;
    b.k = 5;
    return q.size();
  endfunction

  // The output is the return variable of the caller.
  function automatic int retout(input int x);
    void'(stat(retout));
    retout = retout + x;
  endfunction

  // An output passed on to the output of another function.
  function automatic int pass_on(output int o);
    return stat(o);
  endfunction

  reg failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `val`, expected %0h, got %0h", `__LINE__, (exp), (val)); \
      failed = 1'b1; \
    end

  logic signed [15:0] s16;
  logic [3:0] w4;
  logic [7:0] c8 = 8'hFF;
  int arr[4];
  int idx, r, o1, o2, calls, y;
  int q[$];
  real rr;
  string ss;
  Base b, bb;
  Derived d;
  logic [1:0] xi;
  logic [7:0] cc = 8;

  initial begin
    y = 1;
    set5(y);
    `check(y, 6)

    r = ext(-3, s16, w4, c8);
    `check(r, 1)
    `check(s16, -16'sd3)
    `check(w4, 4'hd)
    `check(c8, 8'h00)

    r = stat(o1);
    `check(r, 7)
    `check(o1, 42)

    r = fact(5, calls);
    `check(r, 120)
    `check(calls, 5)

    r = rf(rr, ss);
    `check(r, 1)
    if (rr != 2.5) begin
      $display("FAILED: rr, expected 2.5, got %f", rr);
      failed = 1'b1;
    end
    `check(ss, "hi")

    r = qf(q, bb);
    `check(r, 3)
    `check(q.size(), 3)
    `check(q[2], 3)
    `check(bb.k, 5)

    idx = 2;
    r = stat(arr[idx]) + stat(arr[idx+1]);
    `check(r, 14)
    `check(arr[1], 0)
    `check(arr[2], 42)
    `check(arr[3], 42)

    // An undefined index does not write anything.
    arr[0] = 5;
    xi = 2'bx1;
    r = stat(arr[xi]);
    `check(arr[0], 5)

    `check(retout(3), 45)

    o2 = 0;
    r = pass_on(o2);
    `check(r, 7)
    `check(o2, 42)

    // The outputs of a call are written before the rest of the
    // expression is evaluated.
    r = ext(0, s16, w4, cc) + ext(0, s16, w4, cc);
    `check(cc, 10)
    o1 = 0;
    if (!(stat(o1) == 7 && o1 == 42)) begin
      $display("FAILED: condition");
      failed = 1'b1;
    end

    b = new;
    d = new;
    o1 = 0;
    o2 = 5;
    r = b.get(o1, o2);
    `check(r, 10)
    `check(o1, 1)
    `check(o2, 6)
    b = d;
    r = b.get(o1, o2);
    `check(r, 20)
    `check(o1, 2)
    `check(o2, 8)
    b.k = 9;
    r = b.put(o1);
    `check(r, 10)
    `check(o1, 9)

    if (!failed)
      $display("PASSED");
  end

endmodule
