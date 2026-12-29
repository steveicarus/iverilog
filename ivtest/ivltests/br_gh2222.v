// Check that queues and array patterns can be passed to the input
// arguments of automatic tasks, void functions and class methods. This
// crashed vvp, or the called task got an empty queue.

class C;
  int total = 0;

  task add(int x[$], int size);
    if (x.size() !== size) begin
      $display("FAILED: method, size = %0d, expected %0d", x.size(), size);
    end
    foreach (x[i]) total += x[i];
  endtask
endclass

module test;
  bit failed = 1'b0;
  C c;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): %s = %0d, expected %0d", `__LINE__, `"val`", \
               val, exp); \
      failed = 1'b1; \
    end

  `define check_str(val, exp) \
    if ((val) != (exp)) begin \
      $display("FAILED(%0d): %s = %s, expected %s", `__LINE__, `"val`", \
               val, exp); \
      failed = 1'b1; \
    end

  // The argument is a copy. Changing it must not change the queue of the
  // caller.
  task automatic t_int(int x[$], int size, int last);
    `check(x.size(), size)
    `check(x[size-1], last)
    x[0] = 100;
    x.push_back(101);
    `check(x.size(), size + 1)
  endtask

  function automatic void f_int(int x[$], int size, int last);
    `check(x.size(), size)
    `check(x[size-1], last)
    x[0] = 100;
    x.push_back(101);
    `check(x.size(), size + 1)
  endfunction

  task automatic t_empty(int x[$]);
    `check(x.size(), 0)
  endtask

  task automatic t_str(string x[$]);
    `check(x.size(), 2)
    `check_str(x[1], "b")
  endtask

  task automatic t_real(real x[$]);
    `check(x.size(), 2)
    `check(x[1] == 2.5, 1'b1)
  endtask

  task automatic t_obj(C x[$]);
    `check(x.size(), 1)
    `check(x[0] == c, 1'b1)
  endtask

  task automatic t_dar(int x[]);
    `check(x.size(), 3)
    `check(x[0], 1)
    `check(x[2], 3)
  endtask

  // Every call has its own queue, one element longer than the last one.
  task automatic t_nested(int x[$], int size);
    `check(x.size(), size)
    x.push_back(size);
    if (size < 5) t_nested(x, size + 1);
    `check(x.size(), size + 1)
    `check(x[size], size)
  endtask

  // Call the tasks from an automatic scope, with local queues.
  task automatic t_caller;
    int guard1 = 1;
    int lq[$];
    string ls[$];
    int guard2 = 2;

    t_empty(lq);
    lq.push_back(5);
    lq.push_back(6);
    t_int(lq, 2, 6);
    f_int(lq, 2, 6);
    t_nested(lq, 2);
    `check(lq.size(), 2)
    `check(lq[0], 5)
    `check(lq[1], 6)

    ls.push_back("a");
    ls.push_back("b");
    t_str(ls);
    `check(ls.size(), 2)

    t_int('{7, 8, 9}, 3, 9);
    f_int('{7, 8, 9}, 3, 9);
    t_str('{"a", "b"});
    t_dar('{1, 2, 3});

    `check(guard1, 1)
    `check(guard2, 2)
  endtask

  int q[$];
  string s[$];
  real r[$];
  C o[$];

  initial begin
    c = new;

    t_empty(q);
    q.push_back(3);
    q.push_back(4);
    t_int(q, 2, 4);
    f_int(q, 2, 4);
    t_nested(q, 2);
    `check(q.size(), 2)
    `check(q[0], 3)
    `check(q[1], 4)

    s.push_back("a");
    s.push_back("b");
    t_str(s);

    r.push_back(1.5);
    r.push_back(2.5);
    t_real(r);

    o.push_back(c);
    t_obj(o);

    c.add(q, 2);
    c.add(q, 2);
    `check(c.total, 14)

    // Array patterns
    t_int('{7, 8, 9}, 3, 9);
    f_int('{7, 8, 9}, 3, 9);
    t_str('{"a", "b"});
    t_real('{1.5, 2.5});
    t_dar('{1, 2, 3});

    t_caller;

    if (!failed) $display("PASSED");
  end

endmodule
