// Check that an expression that writes to a variable can be the argument
// of an automatic function, if the variable belongs to an automatic scope.
// The value was written to the variables of the function instead, so the
// variable did not change or vvp crashed.

module test;
  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): %s = %0d, expected %0d", `__LINE__, `"val`", \
               val, exp); \
      failed = 1'b1; \
    end

  class C;
    int value;

    function new(int a, int b);
      value = 10 * a + b;
    endfunction

    function int add(int a);
      return value + a;
    endfunction
  endclass

  function automatic int f_int(int a, int b);
    int x = 100;
    return 10 * a + b;
  endfunction

  function automatic real f_real(real a, int b);
    return a + b;
  endfunction

  function automatic string f_str(string a, int b);
    return a;
  endfunction

  function automatic int f_out(int a, output int o);
    o = a + 1;
    return a;
  endfunction

  function int f_static(int a);
    return a;
  endfunction

  function automatic int f_rec(int n, int depth);
    if (depth == 0) return n;
    f_rec = f_rec(n++, depth - 1);
    `check(n, 5)
  endfunction

  task automatic t;
    int guard1 = 1;
    int i = 4;
    int guard2 = 2;
    int res, out;
    int seed1 = 5, seed2 = 5, num1, num2;
    int aa[int];
    int key = 0;
    int q[$];
    real r = 1.5;
    C c;

    // Increment and decrement operators
    res = f_int(i++, 1);
    `check(res, 41)
    `check(i, 5)
    res = f_int(++i, 1);
    `check(res, 61)
    `check(i, 6)
    res = f_int(1, i--);
    `check(res, 16)
    `check(i, 5)
    `check(f_real(r++, 1) == 2.5, 1'b1)
    `check(r == 2.5, 1'b1)

    // As the argument of a constructor or a method
    c = new(i++, 1);
    `check(c.value, 51)
    `check(i, 6)
    res = c.add(i++);
    `check(res, 57)
    `check(i, 7)

    // System functions that write to an argument
    num1 = $urandom(seed1);
    res = f_int($urandom(seed2), 0);
    `check(seed2, seed1)
    `check(res, 10 * num1)
    res = f_int($sscanf("12", "%d", i), 3);
    `check(res, 13)
    `check(i, 12)

    // Array methods
    aa[3] = 1;
    res = f_int(aa.first(key), 0);
    `check(res, 10)
    `check(key, 3)
    q.push_back(4);
    q.push_back(5);
    res = f_int(q.sum() with (item * 2), 0);
    `check(res, 180)

    // Nested function calls
    res = f_int(f_int(i++, 1), 2);
    `check(res, 1212)
    `check(i, 13)
    res = f_int(f_out(i, out), 1);
    `check(res, 131)
    `check(out, 14)
    res = f_int(f_static(i++), f_static(i++));
    `check(res, 144)
    `check(i, 15)

    `check(f_rec(4, 2), 4)

    `check(guard1, 1)
    `check(guard2, 2)
  endtask

  // A static caller always worked.
  int s = 4;

  initial begin
    `check(f_int(s++, 1), 41)
    `check(s, 5)

    t;

    if (!failed) $display("PASSED");
  end

endmodule
