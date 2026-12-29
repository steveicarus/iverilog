// Protected properties are not accessible outside the class hierarchy.

module test;

  class C;
    protected int x;
    protected string s;
    protected int q[$];
    protected event e;
    protected static int sx;
    protected static string ss;
    protected static int sq[$];
    protected static int a[2];
  endclass

  class Other;
    function int peek(C c);
      return c.x;
    endfunction
  endclass

  C c;
  Other o;

  initial begin
    c = new;
    o = new;
    $display("%0d", c.x);
    c.x = 9;
    $display("%0d", c.s.len());
    c.q.push_back(1);
    -> c.e;
    $display("%0d", C::sx);
    C::sx = 12;
    $display("%0d", C::ss.len());
    $display("%0d", C::sq.size());
    C::a[0] = 5;
    $display("%0d", o.peek(c));
  end

endmodule
