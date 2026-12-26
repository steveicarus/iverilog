// Check that a procedural continuous assignment or a force to an element of a
// queue, dynamic or associative array is an error in any position of an
// l-value concatenation.

class store;
  static int saa[string];
endclass

module test;
  int q[$];
  int d[];
  int aa[string];
  int x, y;
  logic [95:0] v;
  initial begin
    assign {d[0], x} = v;
    assign {x, d[0]} = v;
    assign {x, q[0], y} = v;
    assign {aa["k"], x} = v;
    assign {x, store::saa["k"], y} = v;
    assign {x, {d[0], y}} = v;
    force {d[0], x} = v;
    force {x, d[0]} = v;
    force {x, q[0], y} = v;
    force {aa["k"], x} = v;
    force {x, store::saa["k"], y} = v;
    force {x, {d[0], y}} = v;
  end
endmodule
