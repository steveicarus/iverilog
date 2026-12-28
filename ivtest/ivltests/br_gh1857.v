// GitHub issue #1857: The conditional operator on class handles and on
// virtual interfaces. Either alternative, or both, can be null.

interface bus_if;
  logic [7:0] data;
endinterface

module test;

  class base;
    int v;
    function new(int x);
      v = x;
    endfunction
    virtual function int id();
      return 1;
    endfunction
    function base pick(logic s, base other);
      return s ? this : other;
    endfunction
  endclass

  class left extends base;
    function new(int x);
      super.new(x);
    endfunction
    virtual function int id();
      return 2;
    endfunction
  endclass

  class right extends base;
    function new(int x);
      super.new(x);
    endfunction
    virtual function int id();
      return 3;
    endfunction
  endclass

  class holder;
    base obj;
    function base get(logic s);
      return s ? obj : null;
    endfunction
    function void set(logic s, base x, base y);
      obj = s ? x : y;
    endfunction
  endclass

  bus_if bus1();
  bus_if bus2();
  virtual bus_if vif, vif1;

  base a, b, q;
  left l, l2;
  right r;
  holder h;
  base que[$];
  logic s;
  int calls;
  bit failed;

  `define check(cond) \
    if (!(cond)) begin \
      $display("FAILED(%0d): cond", `__LINE__); \
      failed = 1; \
    end

  function automatic int value(base x);
    return x == null ? -1 : x.v;
  endfunction

  function automatic base make(int x);
    calls = calls + 1;
    make = new(x);
  endfunction

  initial begin
    a = new(1);
    b = new(2);
    l = new(3);
    r = new(4);
    h = new;

    // Two objects of the same class
    s = 1; q = s ? a : b;
    `check(q == a)
    s = 0; q = s ? a : b;
    `check(q == b)

    // null in either or both alternatives
    s = 1; q = s ? a : null;
    `check(q == a)
    s = 0; q = s ? a : null;
    `check(q == null)
    s = 1; q = s ? null : a;
    `check(q == null)
    s = 0; q = s ? null : a;
    `check(q == a)
    s = 0; q = s ? null : null;
    `check(q == null)

    // Derived classes, also without one that is the base of the other
    s = 1; q = s ? l : a;
    `check(q.id() == 2)
    s = 0; q = s ? l : a;
    `check(q.id() == 1)
    s = 0; q = s ? l : r;
    `check(q.id() == 3)
    s = 1; l2 = s ? l : null;
    `check(l2 == l)

    // An undefined condition gives null, unless both are the same object
    s = 1'bx; q = s ? a : b;
    `check(q == null)
    s = 1'bz; q = s ? a : null;
    `check(q == null)
    s = 1'bx; q = s ? a : a;
    `check(q == a)

    // Constant conditions
    q = 1 ? a : null;
    `check(q == a)
    q = 1 ? null : a;
    `check(q == null)
    q = 1'bx ? a : b;
    `check(q == null)

    // Nested
    for (int i = 0; i < 4; i = i + 1) begin
      q = (i == 0) ? a : (i == 1) ? b : (i == 2) ? l : null;
      `check(value(q) == (i == 3 ? -1 : i + 1))
    end

    // Only the selected alternative is evaluated
    calls = 0;
    s = 1; q = s ? make(5) : make(6);
    `check(q.v == 5 && calls == 1)

    // Compare without an assignment
    s = 1;
    `check((s ? a : null) != null)
    `check((s ? null : a) == null)
    `check((s ? null : null) == null)
    `check((s ? l : r) == l)
    `check(a == (s ? a : b))

    // Arguments, return values, properties, queues and $cast
    s = 0;
    `check(value(s ? a : b) == 2)
    `check(value(s ? a : null) == -1)
    `check(a.pick(1, b) == a && a.pick(0, b) == b)
    h.set(1, a, b);
    `check(h.obj == a && h.get(1) == a && h.get(0) == null)
    h.obj = s ? a : l;
    `check(h.obj == l)
    que.push_back(s ? a : b);
    que.push_back(s ? a : null);
    `check(que.size() == 2 && que[0] == b && que[1] == null)
    q = s ? que[1] : que[0];
    `check(q == b)
    `check($cast(l2, s ? a : l) && l2 == l)

    // Virtual interfaces
    bus1.data = 8'd11;
    bus2.data = 8'd22;
    vif1 = bus1;
    s = 1; vif = s ? bus1 : bus2;
    `check(vif.data == 8'd11)
    s = 0; vif = s ? vif1 : bus2;
    `check(vif.data == 8'd22)
    s = 1; vif = s ? null : bus2;
    `check(vif == null)
    `check((s ? vif1 : null) == bus1)

    if (!failed) $display("PASSED");
  end

endmodule
