// Check that non-blocking assignments to class handles are scheduled
// like any other non-blocking assignment.

class C;
  int v;
  function new(int val);
    v = val;
  endfunction
endclass

class H;
  static C h;
endclass

module test;
  C a, b, c;
  C x, y;
  C d1, d2, d3, e1, e2, e3, e4, e5, e6;
  H o;
  event ev;
  int del = 4;
  int cnt = 0;
  int neg = -1;
  int i1, i2;
  logic clk = 1'b1;
  bit failed = 1'b0;

  function C make(int val);
    C tmp;
    tmp = new(val);
    return tmp;
  endfunction

  task check(input bit ok, input int id);
    if (!ok) begin
      $display("FAILED: check %0d", id);
      failed = 1'b1;
    end
  endtask

  initial begin
    b = new(7);
    c = new(9);

    // The handle is sampled when the statement runs, and the variable
    // is not updated before the NBA region.
    a <= b;
    b = c;
    check(a == null, 1);
    #1 check(a != null && a.v == 7, 2);

    // Both right hand sides are sampled before either update.
    x = new(1);
    y = new(2);
    x <= y;
    y <= x;
    check(x.v == 1 && y.v == 2, 3);
    #1 check(x.v == 2 && y.v == 1, 4);

    // The last assignment in the same time step wins.
    a <= x;
    a <= y;
    #1 check(a == y, 5);

    // null and the result of a function.
    a <= null;
    #1 check(a == null, 6);
    a <= make(5);
    #1 check(a != null && a.v == 5, 7);

    // A static property is a variable too.
    o = new;
    o.h <= c;
    check(H::h == null, 8);
    #1 check(H::h == c, 9);

    // Constant and variable intra-assignment delays.
    d1 <= #2 c;
    d2 <= #(del) c;
    #1 check(d1 == null && d2 == null, 10);
    #2 check(d1 == c && d2 == null, 11);
    #2 check(d1 == c && d2 == c, 12);

    // Intra-assignment event controls. A repeat count of zero means
    // that there is no event to wait for.
    e1 <= @(ev) c;
    e2 <= repeat(2) @(ev) c;
    e3 <= repeat(cnt) @(ev) c;
    check(e1 == null && e2 == null && e3 == null, 13);
    #1 check(e1 == null && e2 == null && e3 == c, 14);
    -> ev;
    #1 check(e1 == c && e2 == null, 15);
    -> ev;
    #1 check(e1 == c && e2 == c, 16);

    // A negative repeat count is the same as zero, as for an int.
    e4 <= repeat(-1) @(ev) c;
    e5 <= repeat(neg) @(ev) c;
    i1 <= repeat(-1) @(ev) 5;
    i2 <= repeat(neg) @(ev) 6;
    check(e4 == null && e5 == null && i1 == 0 && i2 == 0, 17);
    #1 check(e4 == c && e5 == c && i1 == 5 && i2 == 6, 18);

    // An edge event control.
    e6 <= @(posedge clk) c;
    clk = 1'b0;
    #1 check(e6 == null, 19);
    clk = 1'b1;
    #1 check(e6 == c, 20);

    // A delay that does not fit in 32 bits.
    d3 <= #(64'd5_000_000_000) c;
    #(64'd4_999_999_999) check(d3 == null, 21);
    #2 check(d3 == c, 22);

    if (!failed) $display("PASSED");
  end
endmodule
