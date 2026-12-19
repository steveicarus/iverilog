// Elements, sizes and reductions of an unpacked array are scalars.

module test;

  class C;
    int q[$];
  endclass

  C c;
  int q[$];
  int x;
  bit failed = 0;

  `define CHK(cond) \
    if (!(cond)) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  initial begin
    c = new;
    q = '{2, 4};
    c.q = '{2, 4};

    x = q[0] + 1;
    `CHK(x == 3);
    x = q[1] * 2;
    `CHK(x == 8);
    x = q[0] >> 1;
    `CHK(x == 1);
    x = q[0] && 1;
    `CHK(x == 1);
    x = q[q[0] - 1];
    `CHK(x == 4);
    x = c.q[0] + 1;
    `CHK(x == 3);
    x = c.q[1] * 2;
    `CHK(x == 8);
    x = c.q[c.q[0] - 1];
    `CHK(x == 4);
    `CHK(q.sum() == 6);
    `CHK(c.q.sum() == 6);
    `CHK(q.size() == 2);
    `CHK(c.q.size() == 2);
    if (q.size()) x = 1;
    if (c.q.size()) x = 1;

    `CHK(|q[0]);
    `CHK(|c.q[0]);
    `CHK(q.size());
    `CHK(c.q.sum());

    if (!failed) $display("PASSED");
  end

endmodule
