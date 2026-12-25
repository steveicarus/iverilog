// Check that $size() of a string class property, or of a string in a queue
// class property, gives the length of the string (GitHub issue #2150).

module test;

  bit failed;

  `define check(expr, exp) \
    if ((expr) !== (exp)) begin \
      $display("FAILED(%0d): %s is %0d, expected %0d", `__LINE__, \
               `"expr`", expr, exp); \
      failed = 1'b1; \
    end

  class C;
    string s;
    string q[$];
    static string st;
    int iq[$];

    function int size_s();
      return $size(s);
    endfunction
  endclass

  function automatic int size_arg(string str);
    return $size(str);
  endfunction

  C c;
  string v;
  byte narrow;

  initial begin
    c = new;

    `check($size(v), 0)
    `check($size(c.s), 0)
    `check(c.size_s(), 0)

    v = "abc";
    c.s = "abcd";
    c.q.push_back("abcdef");
    c.iq.push_back(1);
    c.iq.push_back(2);
    C::st = "ab";

    `check($size(v), 3)
    `check($size(c.s), 4)
    `check(c.size_s(), 4)
    `check($size(c.q[0]), 6)
    `check($size(C::st), 2)
    `check(size_arg(v), 3)

    // The size of the array itself is not changed.
    `check($size(c.q), 1)
    `check($size(c.iq), 2)

    // Use the result in a wider and a narrower expression.
    `check($size(c.s) + 64'd1, 64'd5)
    narrow = $size(c.s);
    `check(narrow, 8'd4)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
