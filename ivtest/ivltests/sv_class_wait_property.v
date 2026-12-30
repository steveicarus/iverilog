// Check that a wait statement wakes up when a class property that its
// condition uses changes, alone and together with other variables.

module test;
  class C; bit done; int n; string s; real r; int q[$]; int d[]; int arr[2];
    task automatic wait_done(int k); wait (done && n == k); endtask
    task set(); done = 1; endtask
  endclass
  C c, c2; int go = 0; int log = 0; bit ok = 1; reg clk = 0;
  `define W(e, st) t0 = $time; fork begin wait (e); log++; if ($time != t0 + 2) begin ok = 0; $display("FAILED line %0d at %0t", `__LINE__, $time - t0); end end begin #2 st; end join_none #6 if (log != ex) begin ok = 0; log = ex; $display("FAILED hang line %0d", `__LINE__); disable fork; end ex++;
  time t0;
  int ex = 1;
  initial begin
    c = new; c.d = new[2];
    `W(c.done, c.set())
    `W(c.done && go == 1, go = 1)
    `W(c.n == 3 && go == 1, c.n = 3)
    `W(c.s == "x", c.s = "x")
    `W(c.r > 1.0, c.r = 2.0)
    `W(c.q.size() == 1, c.q.push_back(1))
    `W(c.q.size() == 0, void'(c.q.pop_front()))
    `W(c.d[1] == 5, c.d[1] = 5)
    `W(c.arr[1] == 5, c.arr[1] = 5)
    `W(c.n == 9, begin c2 = new; c2.n = 9; c = c2; end)
    if (ok) $display("PASSED");
  end
endmodule
