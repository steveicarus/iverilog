// Methods that associative arrays do not have are errors (IEEE1800-2017
// 7.9), in an expression and in a statement. delete() is a void function.

module test;
  int a[int];
  int x;

  initial begin
    a[1] = 10;
    x = a.foo();
    a.foo();
    x = a.pop_front();
    a.push_back(1);
    a.insert(0, 1);
    x = a.len();
    x = a.delete();
  end
endmodule
