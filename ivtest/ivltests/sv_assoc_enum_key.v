// Check that an enum can be the index type of an associative array, and that
// the array matches one with the same index type, also when the enum is named
// through another typedef, a package or a type parameter.

package pkg;
  typedef enum {A0, A1, A2} e1_t;
  typedef e1_t e1b_t;
endpackage

class pool #(type KEY = int);
  static int m[KEY];
  static function automatic int size(ref int arr[KEY]);
    return arr.num();
  endfunction
endclass

class C #(type T = int);
  static int n;
endclass

class D;
  typedef int map_t[pkg::e1b_t];
  extern static function int get(int m[pkg::e1_t]);
  extern static function int get_map(map_t m);
endclass

function int D::get(int m[pkg::e1_t]);
  return m[pkg::A1];
endfunction

function int D::get_map(int m[pkg::e1_t]);
  return m[pkg::A2];
endfunction

module test;
  import pkg::*;

  int a1[e1_t];
  int a2[pkg::e1b_t];
  int a3[e1_t];
  e1_t k;
  string names;
  typedef int map1_t[e1_t];
  typedef int map2_t[enum {B0, B1, B2}];
  typedef int map3_t[int];
  typedef map1_t map1b_t;
  bit failed = 1'b0;

  function automatic void copy(input int i[e1_t], output int o[e1_t],
                               inout int io[e1_t]);
    o = i;
    io[A0] = i[A1] + io[A1];
  endfunction

  `define check(val, exp) \
    if (val !== exp) begin \
      $display("FAILED(%0d). '%s' expected %0d, got %0d", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end

  initial begin
    a2[A2] = 4;
    a2[A1] = 3;
    a1 = a2;
    `check(a1.num(), 2);
    `check(a1[A1], 3);
    `check(a1.exists(A0), 0);
    `check(a1.first(k), 1);
    `check(k, A1);
    foreach (a1[i]) names = {names, i.name()};
    if (names != "A1A2") begin
      $display("FAILED(%0d). foreach visited '%s'", `__LINE__, names);
      failed = 1'b1;
    end

    pool#(e1_t)::m = a2;
    `check(pool#(pkg::e1_t)::m[A2], 4);
    pool#(e1_t)::m[A0] = 5;
    a1 = pool#(e1_t)::m;
    `check(a1.num(), 3);
    `check(pool#(e1_t)::size(a2), 2);

    C#(map1_t)::n = 1;
    C#(map2_t)::n = 2;
    C#(map3_t)::n = 3;
    `check(C#(map1_t)::n, 1);
    `check(C#(map2_t)::n, 2);
    `check(C#(map3_t)::n, 3);
    `check(C#(map1b_t)::n, 1);

    `check(D::get(a2), 3);
    `check(D::get_map(a2), 4);
    a3[A1] = 5;
    copy(a2, a1, a3);
    `check(a1.num(), 2);
    `check(a1[A2], 4);
    `check(a3[A0], 8);
    `check(a3[A1], 5);

    if (!failed) begin
      $display("PASSED");
    end
  end
endmodule
