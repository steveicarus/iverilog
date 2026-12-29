// Check that the methods of a local queue, that nothing was written to so
// far, can be used in the arguments of an automatic task. The empty queue
// was made in the scope of the called task, and vvp crashed.

module test;
  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): %s = %0d, expected %0d", `__LINE__, `"val`", \
               val, exp); \
      failed = 1'b1; \
    end

  task automatic check_args(int a, int b, int exp);
    `check(a, exp)
    `check(b, 8)
  endtask

  task automatic t_int;
    int guard1 = 1;
    int sum[$], product[$], front[$], back[$], dar[];
    int guard2 = 8;

    check_args(sum.sum(), guard2, 0);
    check_args(product.product(), guard2, 1);
    check_args(dar.sum(), guard2, 0);
    // These print a warning, because the queue is empty.
    check_args(front.pop_front(), guard2, 0);
    check_args(back.pop_back(), guard2, 0);

    // The queues can be used after that.
    sum.push_back(2);
    sum.push_back(3);
    front.push_back(4);
    check_args(sum.sum(), guard2, 5);
    check_args(front.pop_front(), guard2, 4);
    `check(sum.size(), 2)
    `check(front.size(), 0)
    `check(guard1, 1)
    `check(guard2, 8)
  endtask

  task automatic t_real;
    int guard1 = 1;
    real sum[$], front[$];
    int guard2 = 8;

    check_args(int'(sum.sum()), guard2, 0);
    check_args(int'(front.pop_front()), guard2, 0);

    sum.push_back(2.0);
    check_args(int'(sum.sum()), guard2, 2);
    `check(guard1, 1)
    `check(guard2, 8)
  endtask

  initial begin
    t_int;
    t_real;

    if (!failed) $display("PASSED");
  end

endmodule
