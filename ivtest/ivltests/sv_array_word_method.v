// Check method calls for an element of an array of objects, strings or
// enumerations.

module test;
  class B;
    int v;
    function new(int x); v = x; endfunction
    function int f(); return v; endfunction
    function int sum(int a, int b); return v + a + b; endfunction
    function int inc(); v++; return v; endfunction
    function void set(int k); v = k; endfunction
    function B me(); return this; endfunction
    virtual function string name(); return "B"; endfunction
    static function int st(int k); return k + 1; endfunction
    task t(output int o); #1 o = v; endtask
  endclass

  class D extends B;
    function new(int x); super.new(x); endfunction
    virtual function string name(); return "D"; endfunction
  endclass

  typedef enum {RED, GREEN} color_t;

  B ba[2], bm[2:1][3];
  D d;
  color_t ca[2];
  string sa[2];
  int i = 1, o, calls = 0;
  bit ok = 1;

  function automatic int idx(); calls++; return 1; endfunction

  `define CHECK(x, y) \
    if ((x) !== (y)) begin \
      ok = 0; \
      $display("FAILED line %0d: %0d, expected %0d", `__LINE__, x, y); \
    end
  `define CHECKS(x, y) \
    if ((x) != (y)) begin \
      ok = 0; \
      $display("FAILED line %0d: %s, expected %s", `__LINE__, x, y); \
    end

  initial begin
    ba[0] = new(3);
    d = new(6);
    ba[1] = d;
    bm[2][0] = new(20);
    bm[1][2] = new(12);

    `CHECK(ba[0].f(), 3)
    `CHECK(ba[i].f(), 6)
    `CHECK(ba[i-1].sum(i, 10), 14)
    `CHECK(ba[i].me().f(), 6)
    `CHECK(ba[i].st(4), 5)
    `CHECK(bm[2][0].f(), 20)
    `CHECK(bm[i][i+1].f(), 12)
    `CHECKS(ba[0].name(), "B")
    `CHECKS(ba[i].name(), "D")
    o = ba[idx()].f();
    `CHECK(o, 6)
    `CHECK(calls, 1)

    ba[i].t(o);
    `CHECK(o, 6)
    ba[0].set(33);
    ba[i].set(44);
    bm[i][2].set(55);
    `CHECK(ba[0].f(), 33)
    `CHECK(ba[1].f(), 44)
    `CHECK(bm[1][2].f(), 55)
    void'(ba[i].inc());
    `CHECK(ba[1].f(), 45)

    ca[1] = GREEN;
    `CHECKS(ca[0].name(), "RED")
    `CHECKS(ca[i].name(), "GREEN")
    `CHECK(ca[i].prev(), RED)

    sa[1] = "abc";
    `CHECK(sa[0].len(), 0)
    `CHECK(sa[1].len(), 3)
    `CHECK(sa[i].len(), 3)
    `CHECK(sa[i+1].len(), 0)
    `CHECKS(sa[i].toupper(), "ABC")
    `CHECKS(sa[1].substr(1, 2), "bc")

    if (ok) $display("PASSED");
  end
endmodule
