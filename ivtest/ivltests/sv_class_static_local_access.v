// Class methods retain access to their own local static properties.

module test;

  class C;
    local static string s;
    local static int q[$];
    local static const int lk = 7;
    local static int a[2];
    static string pub;
    static const int k = 5;
    static int sq[$];

    function bit check();
      C::s = "abc";
      C::q = '{1, 2};
      C::a[0] = C::lk;
      return C::s == "abc" && C::s.len() == 3 &&
             C::q.size() == 2 && C::a[0] == 7;
    endfunction
  endclass

  class Base;
    local static string s;

    function bit check_base();
      Base::s = "base";
      return s == "base" && Base::s == s;
    endfunction
  endclass

  class Derived extends Base;
  endclass

  C c;
  Derived d;

  initial begin
    c = new;
    d = new;
    C::pub = "xyz";
    C::sq = '{10, 20};
    if (c.check() && d.check_base() && C::pub == "xyz" &&
        C::pub.len() == 3 && C::k == 5 && C::sq.size() == 2)
      $display("PASSED");
    else
      $display("FAILED");
  end

endmodule
