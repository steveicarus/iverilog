// A real value can index an integral index associative array through an
// explicit cast (IEEE1800-2017 7.8.4 makes only the implicit cast illegal).

module test;
  int a[int];
  real r = 2.6;
  bit failed = 0;

  initial begin
    a[int'(r)] = 5;
    if (!a.exists(3) || a[3] !== 5 || a.num() != 1) failed = 1;
    if (a[int'(r)] !== 5) failed = 1;
    if (failed)
      $display("FAILED");
    else
      $display("PASSED");
  end
endmodule
