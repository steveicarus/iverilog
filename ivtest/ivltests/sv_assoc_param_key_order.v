// Check that a variable or event declared after an array dimension does not hide
// a type that the dimension names. With -gno-strict-net-var-declaration this must
// not depend on the name of the array, which sets the order of elaboration, or on
// the warnings for the use in $bits() and in @(E).

typedef int T;
typedef int E;

class C;
  static int a[T];
  static int z[T];
  static int T;
endclass

module test;
  int a[T];
  int u[$bits(T)];
  int z[T];
  int T;

  initial @(E);
  class D #(type X = int);
    static int m[E]; // Elaborated after the event control.
  endclass
  event E;

  initial begin
    D#(byte)::m[70] = 1;
    a[70] = 1;
    z[70] = 1;
    C::a[70] = 1;
    C::z[70] = 1;
    if (a.num() === 1 && z.num() === 1 &&
        C::a.num() === 1 && C::z.num() === 1 && D#(byte)::m.num() === 1) begin
      $display("PASSED");
    end else begin
      $display("FAILED");
    end
  end
endmodule
