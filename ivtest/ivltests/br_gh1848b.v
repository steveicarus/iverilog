// Check that a non-blocking assignment of a class handle to a class
// property or to an element of an array is reported as not supported.

class C;
  int v;
endclass

class H;
  C h;
  task set(C val);
    h <= val;
  endtask
endclass

module test;
  C a;
  C arr [2];
  H o;

  initial begin
    a = new;
    o = new;
    o.h <= a;
    arr[1] <= a;
    $display("FAILED");
  end
endmodule
