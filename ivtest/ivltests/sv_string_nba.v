// Check nonblocking assignments to string variables: the plain form, with a
// constant and a variable delay, and with an event control.

module test;
  string a = "one", b = "two", c, d, e; bit clk = 0; int n = 1; bit ok = 1;
  task automatic check(string x, string y); if (x != y) begin ok = 0; $display("FAILED '%s' '%s'", x, y); end endtask
  always @(b) c = b;
  initial begin
    a <= b; b <= a;
    check(a, "one");
    #1 check(a, "two"); check(b, "one"); check(c, "one");
    d <= #3 {a, "x"}; a = "changed";
    #2 check(d, ""); #2 check(d, "twox");
    n = 2; d <= #n "var"; #1 check(d, "twox"); #2 check(d, "var");
    e <= @(posedge clk) "edge"; #1 check(e, ""); clk = 1; #1 check(e, "edge");
    clk = 0; e <= repeat (2) @(posedge clk) "rep"; #1 clk = 1; #1 check(e, "edge"); clk = 0; #1 clk = 1; #1 check(e, "rep");
    e <= repeat (0) @(posedge clk) "zero"; #1 check(e, "zero");
    if (ok) $display("PASSED");
  end
endmodule
