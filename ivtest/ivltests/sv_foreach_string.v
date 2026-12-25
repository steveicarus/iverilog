// foreach over a string visits each character once.

class C;
  string s;
  static string ss = "wxyz";

  function int count();
    count = 0;
    foreach (s[i]) count += 1;
  endfunction

  function int count_static();
    count_static = 0;
    foreach (ss[i]) count_static += 1;
  endfunction
endclass

module test;

  string str;
  C c;
  int n;
  bit failed = 0;

  function int sum(input string arg);
    sum = 0;
    foreach (arg[i]) sum += arg[i];
  endfunction

  task check(input string what, input int got, input int expected);
    if (got !== expected) begin
      $display("FAILED: %s: got %0d, expected %0d", what, got, expected);
      failed = 1;
    end
  endtask

  initial begin
    str = "abc";
    n = 0;
    foreach (str[i]) begin
      if (str[i] !== "a" + i) failed = 1;
      n += 1;
    end
    check("variable", n, 3);

    str = "";
    n = 0;
    foreach (str[i]) n += 1;
    check("empty string", n, 0);

    check("function argument", sum("abc"), 294);

    c = new;
    check("null property", c.count(), 0);
    c.s = "hello";
    check("property", c.count(), 5);
    check("static property", c.count_static(), 4);

    if (!failed) $display("PASSED");
  end

endmodule
