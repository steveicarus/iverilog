// Check blocking assignments with a delay or an event control inside the
// assignment, for whole arrays and other variables that are not vectors. The
// right side is evaluated before the delay.

module test;
  int a[3], b[3], d[], q[$], src[]; byte m2[2][2], n2[2][2]; real r[2], t[2]; string s, sa[2]; reg clk = 0; bit ok = 1;
  class C; int v; endclass
  C c1, c2;
  `define C(x) if (!(x)) begin ok = 0; $display("FAILED line %0d: ", `__LINE__); end
  initial begin
    a = '{1,2,3};
    fork b = #2 a; #1 begin a = '{7,8,9}; `C(b[0] == 0) end join
    `C(b[0] == 1 && b[1] == 2 && b[2] == 3) `C($time == 2)
    src = new[2]; src[0] = 5; src[1] = 6;
    fork d = #2 src; #1 begin src[0] = 50; `C(d.size() == 0) end join
    `C(d.size() == 2 && d[0] == 5 && d[1] == 6)
    q.push_back(4);
    fork q = #2 '{1,2}; #1 `C(q.size() == 1 && q[0] == 4) join
    `C(q.size() == 2 && q[1] == 2)
    m2 = '{'{1,2},'{3,4}};
    n2 = #1 m2; `C(n2[1][0] == 3 && n2[0][1] == 2)
    r = '{1.5, 2.5}; t = #1 r; `C(t[0] == 1.5 && t[1] == 2.5)
    fork b = @(posedge clk) '{4,5,6}; #1 begin `C(b[0] == 1) clk = 1; end join `C(b[2] == 6)
    clk = 0;
    fork b = repeat (2) @(posedge clk) a; begin #1 clk = 1; #1 clk = 0; `C(b[0] == 4) #1 clk = 1; end join `C(b[0] == 7)
    s = #1 "str"; `C(s == "str")
    sa[1] = #1 "elem"; `C(sa[1] == "elem")
    d[1] = #1 77; `C(d[1] == 77)
    a[2] = #1 -5; `C(a[2] == -5)
    c1 = new; c1.v = 9; c2 = #1 c1; `C(c2.v == 9)
    if (ok) $display("PASSED");
  end
endmodule
