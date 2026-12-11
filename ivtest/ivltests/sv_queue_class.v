// Check dynamic arrays and queues of class handles.

class base;
  int v;
  function new(int x = 0);
    v = x;
  endfunction
  virtual function int get();
    return v;
  endfunction
endclass

class derived extends base;
  function new(int x = 0);
    super.new(x);
  endfunction
  virtual function int get();
    return v * 100;
  endfunction
endclass

class holder;
  static base sq[$];
endclass

typedef base base_q[$];

module test;
  base q[$], q2[$];
  base bq[$:1];
  base d[], d2[];
  base_q tq;
  base b, e;
  derived x;
  bit failed = 0;

  `define check(expr, val) \
    if ((expr) !== (val)) begin \
      $display("FAILED(%0d): %s is %0d, expected %0d", `__LINE__, `"expr`", (expr), (val)); \
      failed = 1; \
    end

  function automatic int sum(base a[$]);
    int s = 0;
    foreach (a[i]) begin
      base t;
      t = a[i];
      s += t.get();
    end
    return s;
  endfunction

  function automatic base_q make(int n);
    base_q r;
    for (int i = 0; i < n; i++) begin
      base t;
      t = new(i);
      r.push_back(t);
    end
    return r;
  endfunction

  task automatic add(ref base a[$], input int n);
    base t;
    t = new(n);
    a.push_back(t);
  endtask

  initial begin
    b = new(1);
    x = new(2);

    // Queue methods.
    q.push_back(b);
    q.push_back(x);
    e = new(3);
    q.push_front(e);
    e = new(9);
    q.insert(1, e);
    `check(q.size(), 4)
    `check(sum(q), 3 + 9 + 1 + 200)
    e = q.pop_front();
    `check(e.v, 3)
    e = q.pop_back();
    `check(e.get(), 200)
    `check(q.size(), 2)
    e = q[0];
    `check(e.v, 9)
    q.delete(0);
    e = q[0];
    `check(e, b)

    // Element write, including appending at the end.
    q[0] = x;
    q[q.size()] = b;
    `check(q.size(), 2)
    e = q[0];
    `check(e, x)
    e = q[1];
    `check(e, b)
    `check(q[0] == x, 1)

    // The value is read before the index is set.
    q.insert(0, q[1]);
    e = q[0];
    `check(e, b)
    `check(q.size(), 3)

    // Out of range reads give null.
    e = q[5];
    `check(e == null, 1)

    // Null elements.
    q.push_back(null);
    `check(q[3] == null, 1)

    // Whole queue copy is a copy of the handles.
    q2 = q;
    q2.push_back(b);
    `check(q.size(), 4)
    `check(q2.size(), 5)
    e = q2[0];
    `check(e, b)

    q.reverse();
    e = q[3];
    `check(e, b)

    // Array patterns.
    q = '{x, b};
    `check(sum(q), 201)
    q = {};
    `check(q.size(), 0)

    // Bounded queue.
    bq.push_back(b);
    bq.push_back(x);
    `check(bq.size(), 2)

    // Arguments and return values.
    add(q, 7);
    `check(sum(q), 7)
    tq = make(3);
    e = tq[2];
    `check(e.v, 2)

    // Static class property.
    holder::sq.push_back(x);
    e = holder::sq[0];
    `check(e, x)

    // Dynamic arrays.
    d = new[3];
    `check(d.size(), 3)
    e = d[0];
    `check(e == null, 1)
    d[1] = x;
    e = d[1];
    `check(e.get(), 200)
    d = new[4](d);
    `check(d.size(), 4)
    e = d[1];
    `check(e, x)
    d2 = d;
    d2[1] = b;
    e = d[1];
    `check(e, x)
    d = '{b, x};
    `check(d.size(), 2)
    e = d[0];
    `check(e, b)
    d[0] = d[1];
    e = d[0];
    `check(e, x)
    e = d[9];
    `check(e == null, 1)

    if (!failed)
      $display("PASSED");
  end
endmodule
