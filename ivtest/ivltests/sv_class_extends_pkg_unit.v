// Check that a class declared in the compilation unit scope can extend a
// class declared in a package, either by scoped name or through an import.

package P;
  class Base #(int W = 4);
    int v = W;
    virtual function int get(); return v; endfunction
  endclass
  class Other;
    int o = 5;
  endclass
endpackage

import P::Other;

localparam X = 6;

class Scoped extends P::Base;
endclass

class Param extends P::Base #(X);
  virtual function int get(); return super.get() + 1; endfunction
endclass

class Imported extends Other;
  function int sum(); return o + 1; endfunction
endclass

module test;

  class Local extends Param;
    virtual function int get(); return super.get() * 2; endfunction
  endclass

  bit failed = 0;

  Scoped s;
  Param p;
  Imported i;
  Local l;
  P::Base #(X) h;

  initial begin
    s = new;
    p = new;
    i = new;
    l = new;
    h = l;

    if (s.get() !== 4) begin
      $display("FAILED(1): %0d", s.get());
      failed = 1;
    end
    if (p.get() !== 7) begin
      $display("FAILED(2): %0d", p.get());
      failed = 1;
    end
    if (i.sum() !== 6) begin
      $display("FAILED(3): %0d", i.sum());
      failed = 1;
    end
    if (h.get() !== 14) begin
      $display("FAILED(4): %0d", h.get());
      failed = 1;
    end

    if (!failed)
      $display("PASSED");
    $finish;
  end

endmodule