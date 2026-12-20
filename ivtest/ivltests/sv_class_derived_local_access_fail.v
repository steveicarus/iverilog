// A derived class cannot access local properties declared by its base class.

module test;

  class Base;
    local string s;
    local int x;
    local int q[$];
    local event e;
  endclass

  class Derived extends Base;
    task check();
      $display("%s", s);
      x = 7;
      $display("%0d", s.len());
      $display("%0d", q.size());
      -> e;
    endtask
  endclass

  Derived d;

  initial begin
    d = new;
    d.check();
  end

endmodule
