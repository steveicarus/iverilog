// A queue or dynamic array value that is not a variable cannot be
// passed to a system function.

module top;
  int q[$];
  string s;
  initial begin
    q = '{3, 1, 4};
    s = $sformatf("%p", q.min());
    $display("%s", s);
  end
endmodule
