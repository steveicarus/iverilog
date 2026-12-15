// A real or shortreal associative array index type is illegal
// (IEEE1800-2017 7.8.5).

module test;
  int a[real];
  int b[shortreal];
  int c[realtime];
endmodule
