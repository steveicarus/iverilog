// Check that a parameter with a type that is not supported is reported as such,
// also when the index type of an associative array is a type name. IEEE
// 1800-2023 allows all these dimensions on the parameter name.

typedef int T;
typedef int map_t[T];
typedef int dyn_t[];
typedef int queue_t[$];

interface ifc; endinterface
typedef virtual ifc vif_t;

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
  localparam map_t h = '{default: 0};
  localparam dyn_t i = '{1, 2};
  localparam queue_t j = '{1, 2};
  localparam vif_t k = null;
  localparam chandle l = null;
  sub #(.a('{1: 2})) s();
  C o;
  initial $display("%0d %0d %0d", a[0], b[0], e[0]);
endmodule
