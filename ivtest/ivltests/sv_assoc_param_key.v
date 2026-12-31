// Check that an unpacked dimension that names a type, such as a typedef or a
// type parameter, is an associative array index type (IEEE 1800-2017 7.8),
// and that a dimension that names a value is still an array size.

package pkg;
  typedef bit [3:0] nibble;
endpackage

typedef int W;
typedef int K;
typedef bit [7:0] L;
typedef int P;

class C #(int N = 8);
  typedef bit [N-1:0] key_t;
endclass

class pool #(type KEY = int, type T = int, type ARG = KEY);
  static T m[KEY];
  T obj[KEY]; // Only declared.

  static function int count(ARG a, ARG b);
    T tmp[KEY];
    tmp[a] = 1;
    tmp[b] = 2;
    return tmp.num();
  endfunction

  // The loop variable has the index type of the specialization.
  static function int same_keys(ARG first, ARG last);
    int n = 0;
    foreach (m[i]) begin
      if (i != (n == 0 ? first : last)) return -1;
      n++;
    end
    return n;
  endfunction
endclass

class fixed #(int N = 3);
  static int a[+(N)]; // Not a type.
  localparam W = N + 1;
  static int b[W];
endclass

class later;
  static int m[W];
  static int e[K];

  static function int count_static();
    int tmp[W];
    tmp[70] = 1;
    return tmp.num();
  endfunction

  function int count();
    int tmp[W];
    tmp[70] = 1;
    return tmp.num();
  endfunction

  int W; // These do not hide the types above.
  event K;
endclass

class base1;
  localparam P = 4;
  int K;
  function int L();
    return 0;
  endfunction
endclass

class base2 extends base1;
  typedef byte K; // Hides the property.
  typedef bit [3:0] L; // Hides the method.
endclass

class derived extends base2;
  static int m[K]; // The inherited types.
  static int p[L[1:0]];
  static int e[P]; // An array size, the parameter hides the type.
endclass

class bytes extends pool#(byte);
  static int i[KEY]; // The inherited type parameter.
endclass

class passed #(type A = int) extends pool#(A);
  static int i[KEY];
endclass

module sub #(parameter type KEY = int);
  int m[KEY];
  initial begin
    m[1] = 1;
    m[257] = 2;
  end
endmodule

module test;
  int n[pkg::nibble];
  int c[C#(5)::key_t];
  int d[derived::K];
  sub #(byte) u1();
  sub u2();

  bit failed = 1'b0;
  string s;
  pool#(byte, string) p;
  byte k;
  later l;

  `define check(val, exp) \
    if (val !== exp) begin \
      $display("FAILED(%0d). expected %0d, got %0d", `__LINE__, exp, val); \
      failed = 1'b1; \
    end

  initial begin
    pool#(string, int)::m["b"] = 5;
    pool#(string, int)::m["a"] = 6;
    `check(pool#(string, int)::m.num(), 2);
    `check(pool#(string, int)::m["b"], 5);
    `check(pool#(string, int)::m.first(s), 1);
    `check(s == "a", 1'b1);
    `check(pool#(string, int)::same_keys("a", "b"), 2);

    pool#(byte, int)::m[257] = 1;
    pool#(byte, int)::m[-1] = 2;
    `check(pool#(byte, int)::same_keys(-1, 1), 2);

    pool#(byte, string)::m[-1] = "x";
    `check(pool#(byte, string)::m.num(), 1);
    `check(pool#(byte, string)::m.last(k), 1);
    `check(k, -1);
    `check(pool#(byte, string)::m[-1] == "x", 1'b1);
    p = new;
    `check(p != null, 1'b1);

    `check(pool#(string)::count("a", "b"), 2);
    `check(pool#(string)::count("a", "a"), 1);
    // The int keys 1 and 257 are the same when converted to byte.
    `check(pool#(byte, int, int)::count(1, 257), 1);
    `check(pool#(int)::count(1, 257), 2);

    n[1] = 1;
    n[40'h80_0000_0011] = 3;
    `check(n.num(), 1);
    `check(n[1], 3);
    c[33] = 1;
    c[16] = 2;
    `check(c[1], 1);
    `check(c[16], 2);

    later::m[70] = 1;
    `check(later::m.num(), 1);
    later::e[70] = 1;
    `check(later::e.num(), 1);
    l = new;
    `check(later::count_static(), 1);
    `check(l.count(), 1);
    d[1] = 1;
    d[257] = 2;
    `check(d.num(), 1);
    derived::m[1] = 1;
    derived::m[257] = 2;
    `check(derived::m.num(), 1);
    derived::p[1] = 1;
    derived::p[257] = 2;
    `check(derived::p.num(), 1);
    `check($size(derived::e), 4);

    bytes::i[1] = 1;
    bytes::i[257] = 2;
    `check(bytes::i.num(), 1);
    passed#(byte)::i[1] = 1;
    passed#(byte)::i[257] = 2;
    `check(passed#(byte)::i.num(), 1);
    passed#(int)::i[1] = 1;
    passed#(int)::i[257] = 2;
    `check(passed#(int)::i.num(), 2);

    #1;
    `check(u1.m.num(), 1);
    `check(u2.m.num(), 2);

    `check($size(fixed#(3)::a), 3);
    `check($size(fixed#(3)::b), 4);
    `check($size(fixed#(5)::b), 6);

    if (!failed) begin
      $display("PASSED");
    end
  end
endmodule
