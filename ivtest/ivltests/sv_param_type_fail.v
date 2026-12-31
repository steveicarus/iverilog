// Check that a parameter with a type that is not supported yet is reported as
// such, also when the index type of an associative array is a type name.

typedef int T;

class C;
  localparam int a[T] = '{default: 0};
endclass

module sub #(parameter int a[T] = '{default: 0}) ();
  int x = a[2];
endmodule

module test;
  localparam int a[T] = '{default: 0};
  localparam int b[byte] = '{default: 0};
  localparam int c[string] = '{default: 0};
  localparam int d[*] = '{default: 0};
  localparam int e[] = '{1, 2};
  localparam int f[$] = '{1, 2};
  localparam C g = null;
  sub #(.a('{1: 2})) s();
  C o;
  initial $display("%0d %0d %0d", a[0], b[0], e[0]);
endmodule
