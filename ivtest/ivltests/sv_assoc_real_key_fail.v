// A real index value is illegal for a wildcard index (IEEE1800-2017 7.8.1)
// and an integral index (7.8.4) associative array.

module test;
  int w[*];
  int i[int];
  real r = 1.0;
  shortreal s = 2.0;
  int v;

  initial begin
    w[r] = 1;
    i[r] = 1;
    i[s] = 1;
    v = w[r];
    v = i[1.5];
    if (i.exists(r)) v = 0;
  end
endmodule
