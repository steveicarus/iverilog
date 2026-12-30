// Check default arguments that call a function which is elaborated later. The
// functions of a scope are elaborated in the order of their names.

module test;
  typedef class D;

  class C;
    int n = 4;
    // "me", "val" and "make" are elaborated after "k", "by_this" and "from_d".
    function int k(C x = me()); return x.n; endfunction
    function int by_this(C x = this.me()); return x.n + 1; endfunction
    function int from_d(D x = D::make(7)); return x.v; endfunction
    task t(output int o, input C x = me()); o = x.n + 2; endtask
    function C me(); return this; endfunction
    // This is not a constant function, and it is not used as one.
    function int f(int x = val()); return x; endfunction
    function int val(); return n + $urandom_range(0); endfunction
  endclass

  class D;
    int v;
    function new(int a); v = a; endfunction
    static function D make(int a); D d; d = new(a); return d; endfunction
  endclass

  C c, c2;
  D d;
  int o;
  bit ok = 1;

  function automatic int late(C x = zz()); return x.n; endfunction
  function automatic C zz(); return c2; endfunction

  `define CHECK(x, y) \
    if ((x) !== (y)) begin \
      ok = 0; \
      $display("FAILED line %0d: %0d, expected %0d", `__LINE__, x, y); \
    end

  initial begin
    c = new;
    c2 = new;
    c2.n = 20;
    d = new(8);
    `CHECK(c.k(c2), 20)
    `CHECK(c.by_this(c2), 21)
    `CHECK(c.from_d(d), 8)
    c.t(o, c2);
    `CHECK(o, 22)
    `CHECK(c.f(6), 6)
    `CHECK(late(c), 4)
    if (ok) $display("PASSED");
  end
endmodule
