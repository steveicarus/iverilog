// Check wait statements on class properties inside a method, with two threads
// that wait for the same object.

module test;
  class C; bit done; int n;
    task wait_done(int k); wait (done && n == k); endtask endclass
  C c; int r = 0;
  initial begin c = new;
    fork begin c.wait_done(2); r += ($time == 3); end begin c.wait_done(4); r += 10 * ($time == 5); end join_none
    #1 c.done = 1; #2 c.n = 2; #2 c.n = 4; #1 if (r == 11) $display("PASSED"); else $display("FAILED %0d", r); $finish; end
  initial #50 $display("FAILED timeout");
endmodule
