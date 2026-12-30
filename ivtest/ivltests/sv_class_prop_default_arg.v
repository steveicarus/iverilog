// Check that the default value of an argument can call a function that uses
// the properties of a class.

package p;
  class C;
    int n = 4;
  endclass
  C g = new;
  function automatic int f(); return g.n; endfunction
  function automatic int k(int x = f()); return x; endfunction
endpackage

module test;
  import p::*;

  class A;
    int z = 1;
  endclass

  class D extends A;
    int n = 10;
    static int s = 100;
    int q[$];
  endclass

  class G #(type T = int);
    T n = 20;
  endclass

  class H extends G#(shortint);
    int e = 5;
  endclass

  // A property is another specialization of the class.
  class Box #(int W = 4);
    Box#(7) other;
    int w = W;
  endclass

  D d = new;
  Box box = new;
  G#(byte) gb = new;
  G#(int) gi = new;
  H h = new;
  bit failed = 1'b0;

  function automatic int f1(); return d.n + d.z + D::s; endfunction
  function automatic int k1(int x = f1()); return x; endfunction

  function automatic int f2(); return gb.n + h.n + h.e; endfunction
  function automatic int k2(int x = f2()); return x; endfunction

  function automatic int f3();
    G#(int) g;
    g = gi;
    return g.n + 1;
  endfunction
  function automatic int k3(int x = f3()); return x; endfunction

  task automatic t1(output int o, input int x = f1()); o = x; endtask

  // A class that comes later in the order of the names.
  typedef class Zlast;
  Zlast zz;

  class Zlast;
    int m = 30;
  endclass


  function automatic int f5(); return zz.m; endfunction
  function automatic int k5(int x = f5()); return x; endfunction

  function automatic int f4(); return box.w; endfunction
  function automatic int k4(int x = f4()); return x; endfunction

  if (1) begin : b
    class E;
      int m = 8;
    endclass
    E e = new;
    function automatic int f(); return e.m; endfunction
    function automatic int k(int x = f()); return x; endfunction
  end

  task check(input int line, input int val, input int exp);
    if (val !== exp) begin
      $display("FAILED(%0d): got %0d, expected %0d", line, val, exp);
      failed = 1'b1;
    end
  endtask

  int r;

  initial begin
    #1 zz = new;
    check(`__LINE__, k(), 4);
    check(`__LINE__, k1(), 111);
    check(`__LINE__, k1(2), 2);
    check(`__LINE__, k2(), 45);
    check(`__LINE__, k3(), 21);
    t1(r);
    check(`__LINE__, r, 111);
    check(`__LINE__, k5(), 30);
    check(`__LINE__, k4(), 4);
    check(`__LINE__, b.k(), 8);
    if (!failed) $display("PASSED");
  end
endmodule
