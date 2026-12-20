// Inherited methods retain access to the local properties of their class.

module test;

  class Base;
    local string s;
    local int q[$];
    int x;

    function new(string value);
      s = value;
      q.push_back(1);
      x = 7;
    endfunction

    function bit check_base(Base other);
      return s == "abc" && s.len() == 3 && q.size() == 1 &&
             other.s == "hello";
    endfunction
  endclass

  class Derived extends Base;
    local int y;

    function new();
      super.new("abc");
      y = 5;
    endfunction

    function int sum();
      return x + y;
    endfunction
  endclass

  Base b;
  Derived d;

  initial begin
    b = new("hello");
    d = new;
    if (d.check_base(b) && d.sum() == 12)
      $display("PASSED");
    else
      $display("FAILED");
  end

endmodule
