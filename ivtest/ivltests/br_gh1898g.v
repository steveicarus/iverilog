// Check that waiting for or triggering the event of an object through a
// null handle is reported as an error.

module test;

  class C;
    event e;
  endclass

  C o;

  // This runs before o is set, so it waits through a null handle.
  always @(o.e) $display("FAILED: woke up");

  initial begin
    o = new;
    -> o.e;
    o = null;
    -> o.e;
    #1 $display("PASSED");
  end

endmodule
