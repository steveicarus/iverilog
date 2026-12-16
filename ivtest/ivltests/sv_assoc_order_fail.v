// The array ordering methods reverse(), sort(), rsort() and shuffle() do
// not apply to associative arrays (IEEE1800-2017 7.12.2).

module test;
  int a[int];
  string s[string];
  int x;

  initial begin
    a[1] = 10;
    a[0] = 20;
    a.sort();
    a.rsort();
    a.reverse();
    s.shuffle();
    a.sort() with (item);
    s.rsort(v) with (v.len());
    x = a.sort();
  end
endmodule
