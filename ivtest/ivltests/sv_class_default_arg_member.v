// Check default arguments that use members of the object that the method is
// called for.

module test;
  class B; int bias = 10; static int st = 7; int arr[3];
    function new(int b); bias = b; arr[1] = b * 2; endfunction
    function int f(int a = bias, int c = 3); return a * 100 + c; endfunction
    function int g(int a = arr[1]); return a; endfunction
    function int h(int a = st); return a; endfunction
    function int get(); return bias; endfunction
    function int j(int a = get()); return a; endfunction
    task t(output int o, input int a = bias + 1); #1 o = a; endtask
    function B me(); return this; endfunction
    function int with_obj(B x = me(), int a = 1); return x.bias + a; endfunction
    virtual function int v(int a = bias); return a; endfunction
    function int self(); return f() + this.f(1); endfunction
  endclass
  class D extends B; function new(int b); super.new(b); endfunction
    virtual function int v(int a = bias * 2); return -a; endfunction endclass
  class H; B m; function new; m = new(42); endfunction endclass
  B b, b2; D d; H h; B ba[2]; int o, i = 1; bit ok = 1;
  `define C(x, y) if ((x) !== (y)) begin ok = 0; $display("FAILED line %0d: %0d", `__LINE__, x); end
  initial begin
    b = new(5); b2 = new(6); d = new(8); h = new; ba[1] = b2;
    `C(b.f(), 503) `C(b2.f(), 603) `C(b.f(1), 103) `C(b.f(.c(4)), 504) `C(b.g(), 10) `C(b.h(), 7) `C(b.j(), 5) `C(b2.j(), 6)
    b.t(o); `C(o, 6) b2.t(o, 2); `C(o, 2)
    `C(b.v(), 5) `C(d.v(), -16) `C(d.f(), 803) `C(h.m.f(), 4203) `C(b.self(), 503 + 103)
    `C(b.with_obj(), 6) `C(b2.with_obj(), 7) `C(b.with_obj(b2), 7)
    if (ok) $display("PASSED");
  end
endmodule
