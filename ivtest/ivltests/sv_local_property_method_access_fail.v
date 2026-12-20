// Calling a method on a local property requires access to the property.

module test;

  class Inner;
    function int get();
      return 5;
    endfunction
  endclass

  class C;
    local string s;
    local int q[$];
    local int d[];
    local Inner in;
  endclass

  C c;

  initial begin
    c = new;
    $display("%0d", c.s.len());
    $display("%0d", c.q.size());
    $display("%0d", c.d.sum());
    $display("%0d", c.in.get());
  end

endmodule
