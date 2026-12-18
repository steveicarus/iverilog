// Regression: class queue property locator methods.

module test;

  bit failed = 1'b0;

  `define check(val, exp) do     if ((val) !== (exp)) begin       $display("FAILED(%0d). '%s' expected %0d, got %0d", `__LINE__, `"val`", exp, val);       failed = 1'b1;     end   while (0)

  class C;
    int q[$];
    logic [0:7] frames[$];
  endclass

  C c;
  int r[$];

  initial begin
    c = new;
    c.q = '{4, 7, 2, 5, 7, 1, 6, 3, 1};

    r = c.q.find() with (item > 3);
    `check(r.size, 5);
    `check(r[0], 4);
    `check(r[4], 6);

    r = c.q.find_last_index() with (item < 3);
    `check(r.size, 1);
    `check(r[0], 8);

    c.frames = '{8'h80, 8'h01, 8'ha0};
    r = c.frames.find_index() with (item[0]);
    `check(r.size, 2);
    `check(r[0], 0);
    `check(r[1], 2);

    r = c.q.unique() with (item > 2);
    `check(r.size, 2);
    `check(r[0], 4);
    `check(r[1], 2);

    r = c.q.unique_index() with (item > 2);
    `check(r.size, 2);
    `check(r[0], 0);
    `check(r[1], 2);

    r = c.q.min();
    `check(r.size, 1);
    `check(r[0], 1);

    r = c.q.max() with (item < 7);
    `check(r.size, 1);
    `check(r[0], 6);

    r = c.q.max();
    `check(r.size, 1);
    `check(r[0], 7);

    c.q = '{2, 3, 4};
    `check(c.q.product(), 24);
    `check(c.q.sum() with (item + 1), 12);
    `check(c.q.product() with (item + 1), 60);

    c.q = '{1, 2, 3};
    c.q.reverse();
    `check(c.q[0], 3);
    `check(c.q[1], 2);
    `check(c.q[2], 1);

    c.q = '{3, 1, 2};
    c.q.sort();
    `check(c.q[0], 1);
    `check(c.q[1], 2);
    `check(c.q[2], 3);

    if (!failed)
      $display("PASSED");
  end
endmodule
