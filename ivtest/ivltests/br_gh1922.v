// Pre/post increment and decrement of a class property (issue 1922).
module main;
  class C;
    int n = 3;
  endclass

  C c;
  int r;
  bit failed = 1'b0;

  initial begin
    c = new;
    r = c.n++;
    if (r !== 3 || c.n !== 4) failed = 1'b1;
    r = ++c.n;
    if (r !== 5 || c.n !== 5) failed = 1'b1;
    r = c.n--;
    if (r !== 5 || c.n !== 4) failed = 1'b1;
    r = --c.n;
    if (r !== 3 || c.n !== 3) failed = 1'b1;
    if (failed) $display("FAILED");
    else $display("PASSED");
  end
endmodule
