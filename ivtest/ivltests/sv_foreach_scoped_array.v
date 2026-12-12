// foreach accepts package and class scoped array names.

package P;
  int a[3];
endpackage

class C;
  static int q[3];
  static int m[2][3];
endclass

module test;

  int n = 0;
  bit failed = 0;

  initial begin
    foreach (P::a[i]) begin
      if (i < 0 || i > 2) failed = 1;
      n += 1;
    end
    if (n != 3) failed = 1;

    n = 0;
    foreach (C::q[i]) begin
      if (i < 0 || i > 2) failed = 1;
      n += 1;
    end
    if (n != 3) failed = 1;

    n = 0;
    foreach (C::m[i,j]) begin
      if (i < 0 || i > 1 || j < 0 || j > 2) failed = 1;
      n += 1;
    end
    if (n != 6) failed = 1;

    if (!failed) $display("PASSED");
  end

endmodule
