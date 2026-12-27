// Check bounds and direction of selected elements of queue and dynamic array
// class properties.

module test;

  bit failed = 1'b0;

  `define check(expr, exp) \
    if ((expr) !== (exp)) begin \
      $display("FAILED(%0d): %s is %0d, expected %0d", `__LINE__, \
               `"expr`", expr, exp); \
      failed = 1'b1; \
    end

  class C;
    int q[$];
    int d[];
    logic [3:0][7:0] pq[$];
  endclass

  C c;
  int i = 0;

  initial begin
    c = new;
    c.q.push_back(1);
    c.d = new[1];
    c.pq.push_back(1);

    `check($left(c.q[0]), 31)
    `check($right(c.q[0]), 0)
    `check($high(c.q[0]), 31)
    `check($low(c.q[0]), 0)
    `check($increment(c.q[0]), 1)
    `check($left(c.q[i]), 31)
    `check($right(c.q[i]), 0)
    `check($increment(c.q[i]), 1)
    `check($left(c.d[0]), 31)
    `check($right(c.d[0]), 0)
    `check($left(c.pq[0]), 3)
    `check($right(c.pq[0]), 0)
    `check($left(c.pq[0], 2), 7)
    `check($right(c.pq[0], 2), 0)
    `check($increment(c.pq[0], 2), 1)
    `check($size(c.pq[0], 2), 8)
    `check($size(c.pq[0], 3), 'x)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
