// Ref ports are not supported yet; check that the compiler reports
// an error instead of aborting.

module m(ref int x);
endmodule

module test;
  int y;
  m u(y);
endmodule
