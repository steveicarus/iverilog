// Check that an expression that writes to a variable can be the argument
// of an automatic task or void function, if the variable belongs to an
// automatic scope. The value was written to the variables of the task
// instead, so the variable did not change or vvp crashed.

module test;
  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): %s = %0d, expected %0d", `__LINE__, `"val`", \
               val, exp); \
      failed = 1'b1; \
    end

  class C;
    int value = 7;

    static function C get(output int count);
      C c = new;
      count = 1;
      return c;
    endfunction

    task check_value(int a, int exp);
      `check(value, 7)
      `check(a, exp)
    endtask
  endclass

  // The local variable is there to notice writes to the wrong variable.
  task automatic t_int(int a, int b, int exp_a, int exp_b);
    int x = 100;
    `check(a, exp_a)
    `check(b, exp_b)
    `check(x, 100)
  endtask

  function automatic void f_void(int a, int exp);
    int x = 100;
    `check(a, exp)
    `check(x, 100)
  endfunction

  task automatic t_real(real a, real exp);
    `check(a == exp, 1'b1)
  endtask

  task automatic t_str(string a, int exp);
    `check(a.len(), exp)
  endtask

  task automatic t_dar(int a[], int exp);
    `check(a.size(), 2)
    `check(a[1], exp)
  endtask

  task automatic t_arr(int a[2], int exp0, int exp1);
    `check(a[0], exp0)
    `check(a[1], exp1)
  endtask

  task automatic t_obj(C a, int exp);
    `check(a.value, exp)
  endtask

  task automatic t_inout(int a, inout int b, output int c);
    b += a;
    c = a;
  endtask

  // The next level of the task has the same variables.
  task automatic t_rec(int n, int depth);
    int k = n;
    if (depth > 0) begin
      t_rec(k++, depth - 1);
      `check(k, n + 1)
    end
    `check(n, 4)
  endtask

  function automatic int f_int(int a, output int o);
    o = a + 1;
    return a;
  endfunction

  typedef int dar_t[];

  function automatic dar_t f_dar(output int o);
    dar_t d = new[2];
    d[1] = 5;
    o = 2;
    return d;
  endfunction

  function dar_t f_dar_static(output int o);
    f_dar_static = new[2];
    f_dar_static[1] = 6;
    o = 3;
  endfunction

  task automatic t;
    int guard1 = 1;
    int i = 4;
    int guard2 = 2;
    int out;
    int seed1 = 5, seed2 = 5, num;
    int aa[int];
    int key = 0;
    int q[$];
    int arr[4];
    real r = 1.5;
    string s = "%d";
    C c = new;

    // Increment and decrement operators
    t_int(i++, 1, 4, 1);
    `check(i, 5)
    t_int(++i, 1, 6, 1);
    `check(i, 6)
    t_int(1, i--, 1, 6);
    `check(i, 5)
    t_int(i++, i++, 5, 6);
    `check(i, 7)
    t_int((i > 0) ? i++ : 0, 3 + i--, 7, 11);
    `check(i, 7)
    f_void(i++, 7);
    `check(i, 8)
    c.check_value(i++, 8);
    `check(i, 9)
    t_real(r++, 1.5);
    `check(r == 2.5, 1'b1)
    t_rec(4, 2);

    // Array pattern
    t_arr('{i++, i}, 9, 10);
    `check(i, 10)

    // System functions that write to an argument
    num = $urandom(seed1);
    t_int($urandom(seed2), 1, num, 1);
    `check(seed2, seed1)
    t_int($sscanf("12", "%d", i), 1, 1, 1);
    `check(i, 12)

    // Array methods
    aa[3] = 1;
    t_int(aa.first(key), 1, 1, 1);
    `check(key, 3)
    q.push_back(4);
    q.push_back(5);
    t_int(q.sum() with (item * 2), 1, 18, 1);
    t_int(q.pop_front(), q.size(), 4, 1);

    // Function calls
    t_int(f_int(i, out), 1, 12, 1);
    `check(out, 13)
    t_str($sformatf(s, i++), 11);
    `check(i, 13)
    out = 0;
    t_obj(C::get(out), 7);
    `check(out, 1)
    t_dar(f_dar(out), 5);
    `check(out, 2)
    t_dar(f_dar_static(out), 6);
    `check(out, 3)

    // Output arguments, with an index that is a variable
    i = 2;
    arr[2] = 10;
    t_inout(i++, arr[2], arr[i]);
    `check(i, 3)
    `check(arr[2], 12)
    `check(arr[3], 2)

    `check(guard1, 1)
    `check(guard2, 2)
  endtask

  // A static caller always worked.
  int s = 4;

  initial begin
    t_int(s++, 1, 4, 1);
    `check(s, 5)

    t;

    // An automatic variable of a block
    begin
      automatic int i = 4;
      t_int(i++, 1, 4, 1);
      `check(i, 5)
    end

    if (!failed) $display("PASSED");
  end

endmodule
