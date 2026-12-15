// Check that elements of nested dynamic array and queue typed class
// properties can be used as lvalues.

module test;

  bit failed = 1'b0;

  `define check(val, exp) do \
    if (val !== exp) begin \
      $display("FAILED(%0d). '%s' expected %0d, got %0d", `__LINE__, `"val`", exp, val); \
      failed = 1'b1; \
    end \
  while(0)

  class C;
    C c;
    int d[];
    int q[$];
    real r[];
  endclass

  initial begin
    C c1, c2, c3;

    c1 = new;
    c1.c = new;
    c1.c.c = new;
    c2 = c1.c;
    c3 = c2.c;

    c2.d = new[2];
    c2.q.push_back(0);
    c2.q.push_back(0);
    c2.r = new[1];
    c3.q.push_back(0);

    c1.c.d[1] = 10;
    c1.c.q[0] = 20;
    c1.c.q[1] = 30;
    c1.c.q[1] += 5;
    c1.c.r[0] = 1.5;
    c1.c.c.q[0] = 40;

    `check(c2.d[0], 0);
    `check(c2.d[1], 10);
    `check(c2.q[0], 20);
    `check(c2.q[1], 35);
    if (c2.r[0] != 1.5) begin
      $display("FAILED(%0d). c2.r[0] expected 1.5, got %f", `__LINE__, c2.r[0]);
      failed = 1'b1;
    end
    `check(c3.q[0], 40);
    `check(c1.d.size(), 0);
    `check(c1.q.size(), 0);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
