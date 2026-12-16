// The associative array methods can be called as statements on a static
// class property, through a handle or from inside the class (IEEE1800-2017
// 7.9, 13.4.1).

module test;
  class C;
    static int sa[string];
    function void f(output string k);
      void'(sa.last(k));
    endfunction
  endclass

  C c;
  string k1, k2, k3;
  bit failed = 0;

  initial begin
    c = new;
    C::sa["x"] = 1;
    C::sa["a"] = 2;
    C::sa["m"] = 3;
    void'(c.sa.first(k1));
    k2 = k1;
    c.sa.next(k2);
    c.f(k3);
    if (k1 != "a" || k2 != "m" || k3 != "x") failed = 1;
    c.sa.delete("m");
    if (C::sa.num() != 2 || C::sa.exists("m")) failed = 1;

    if (failed)
      $display("FAILED");
    else
      $display("PASSED");
  end
endmodule
