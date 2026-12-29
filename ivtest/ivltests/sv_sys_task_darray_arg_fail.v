// The arguments of $monitor and $strobe are read after the call, so a
// queue value that is not a variable is not supported there.

module top;
  int q[$] = '{3, 1, 4};
  int d[] = '{9, 2};
  initial begin
    $monitor("%p", q.min());
    $strobeh("%p", d.unique());
  end
endmodule
