// Check that a nonblocking assignment to an element of a queue, dynamic or
// associative array is an error in any position of an l-value concatenation.

class inner;
  int d[];
endclass

class store;
  int q[$];
  inner o;
  static int saa[string];
endclass

module test;
  store a;
  int q[$];
  int d[];
  int aa[string];
  int x, y;
  logic [95:0] v;
  initial begin
    {d[0], x} <= v;
    {x, d[0]} <= v;
    {x, q[0], y} <= v;
    {x, a.q[0], y} <= v;
    {x, a.o.d[0]} <= v;
    {a.o.d[0], x} <= v;
    {aa["k"], x} <= v;
    {x, store::saa["k"], y} <= v;
    {x, {d[0], y}} <= v;
    {{x, q[0]}, y} <= v;
  end
endmodule
