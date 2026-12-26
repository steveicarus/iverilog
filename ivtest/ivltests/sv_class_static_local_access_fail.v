// Class scope resolution cannot bypass local property access checks.

module test;

  class C;
    local static string s = "abc";
    local static int q[$];
    local static const int lk = 7;
    local static int a[2];
  endclass

  class Base;
    local static string s;
  endclass

  class Derived extends Base;
    task check();
      $display("%s", Base::s);
      $display("%s", Derived::s);
    endtask
  endclass

  class Other;
    task check();
      $display("%s", C::s);
    endtask
  endclass

  initial begin
    $display("%s", C::s);
    C::s = "changed";
    $display("%0d", C::s.len());
    $display("%0d", C::q.size());
    $display("%0d", C::lk);
    C::a[0] = 5;
    $display("%0d", C::a[0]);
  end

endmodule
