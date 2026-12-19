// Check that built-in string methods can be called on a string class
// property, both from a method of the class and through a class handle.

module test;
  class C;
    string m_name;
    static string s_name = "Static";
    function int n();
      return this.m_name.len();
    endfunction
    function string up();
      return m_name.toupper();
    endfunction
    function string sub(int i, int j);
      return m_name.substr(i, j);
    endfunction
    function byte ch(int i);
      return m_name.getc(i);
    endfunction
    function int cmp(string o);
      return m_name.compare(o);
    endfunction
    function int sl();
      return s_name.len();
    endfunction
  endclass
  C o;
  initial begin
    o = new;
    o.m_name = "hello";
    $display("%0d %s %s %c %0d %0d %0d %s", o.n(), o.up(), o.sub(1, 3), o.ch(4),
             o.cmp("hello"), o.sl(), o.m_name.atoi(), o.s_name.tolower());
    if (o.n() == 5 && o.up() == "HELLO" && o.sub(1,3) == "ell" && o.ch(4) == "o"
        && o.cmp("hello") == 0 && o.sl() == 6 && o.m_name.len() == 5)
      $display("PASSED");
    else
      $display("FAILED");
  end
endmodule
