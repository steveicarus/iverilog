// A class method may access local properties on any instance of its class.

module test;

  class C;
    local string s;
    local int q[$];
    string name = "test";

    function new(string value);
      s = value;
      q.push_back(1);
    endfunction

    function bit check(C other);
      return s.len() == 3 && s.toupper() == "ABC" &&
             q.size() == 1 && other.s.len() == 5;
    endfunction
  endclass

  C a, b;

  initial begin
    a = new("abc");
    b = new("hello");
    if (a.check(b) && a.name.len() == 4)
      $display("PASSED");
    else
      $display("FAILED");
  end

endmodule
