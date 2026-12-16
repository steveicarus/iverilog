// The array locator and reduction methods apply to associative arrays
// (IEEE1800-2017 7.12.1, 7.12.3), but are not supported yet.

module test;
  int a[int];
  int q[$];
  int x;

  initial begin
    a[1] = 10;
    q = a.find(v) with (v > 1);
    q = a.find_index with (item > 1);
    q = a.min();
    q = a.unique();
    x = a.sum();
    x = a.xor() with (item * 2);
    a.sum();
    a.max();
  end
endmodule
