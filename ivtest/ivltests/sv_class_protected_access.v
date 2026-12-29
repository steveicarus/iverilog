// Protected class properties are accessible in their class and subclasses.

module test;

  class Base;
    protected int x;
    protected string s;
    protected int q[$];
    protected event e;
    protected static int sx;
    protected static string ss;

    function new();
      x = 7;
      s = "abc";
      q.push_back(1);
      sx = 11;
      ss = "xy";
    endfunction

    function bit check_base();
      return x == 7 && s == "abc" && s.len() == 3 && q.size() == 1 &&
             sx == 11 && ss == "xy" && ss.len() == 2;
    endfunction

    task wait_event();
      @(e);
    endtask
  endclass

  class Derived extends Base;
    function new();
      super.new();
    endfunction

    function bit update();
      x = x + 1;
      s = {s, "d"};
      q.push_back(2);
      sx = sx + 1;
      ss = {ss, "z"};
      return x == 8 && s == "abcd" && s.len() == 4 && q.size() == 2 &&
             sx == 12 && ss == "xyz" && ss.len() == 3;
    endfunction

    function bit check_other(Base other);
      return other.x == 7 && other.s == "abc" && other.q.size() == 1 &&
             other.sx == 12 && other.ss == "xyz";
    endfunction

    function bit check_class_scope();
      return Base::sx == 12 && Derived::sx == 12 &&
             Base::ss == "xyz" && Derived::ss == "xyz" &&
             Base::ss.len() == 3;
    endfunction

    task trigger_event();
      -> e;
    endtask
  endclass

  Base b;
  Derived d;

  initial begin
    b = new;
    d = new;
    fork
      d.wait_event();
      begin
        #1;
        d.trigger_event();
      end
    join

    if (b.check_base() && d.update() && d.check_other(b) &&
        d.check_class_scope())
      $display("PASSED");
    else
      $display("FAILED");
  end

endmodule
