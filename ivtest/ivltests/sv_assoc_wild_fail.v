// A wildcard index associative array may not be used in a foreach loop
// or with the first(), last(), next() and prev() methods
// (IEEE1800-2017 7.8.1).

module test;
  int a[*];
  int k;
  int r;

  initial begin
    a[1] = 1;
    foreach (a[i]) $display(i);
    r = a.first(k);
    r = a.last(k);
    r = a.next(k);
    r = a.prev(k);
  end
endmodule
