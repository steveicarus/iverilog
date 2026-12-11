// Increment of an element of a class property queue is not supported
// and must be rejected at compile time (issue 1922).
module main;
  class C;
    int q[$];
  endclass

  C c;
  int r;

  initial begin
    c = new;
    c.q = {1, 2, 3};
    r = c.q[1]++;
    $display("FAILED");
  end
endmodule
