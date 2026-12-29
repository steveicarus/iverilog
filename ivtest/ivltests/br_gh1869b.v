// GitHub issue #1869: Check the inherited types and parameters when the base
// class or the derived class has parameters. Each specialization of the base
// class has its own types and values.

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %0d, got %0d", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  class Base #(type T = int, int W = 4);
    typedef T item_t;
    typedef logic [W-1:0] vec_t;
    typedef Base #(T, W) base_t;
    localparam int TWICE = W * 2;
    base_t link;
  endclass

  class Default extends Base;
    item_t item;
    vec_t vec;
    function int twice;
      return TWICE;
    endfunction
  endclass

  class Fixed extends Base #(byte, 12);
    item_t item;
    vec_t vec;
    T value;
    function int twice;
      return TWICE;
    endfunction
    function void connect;
      base_t handle;
      handle = this;
      link = handle;
    endfunction
  endclass

  class Generic #(int N = 3) extends Base #(shortint, N);
    localparam int SIZE = TWICE + 1;
    item_t item;
    vec_t vec;
    logic [SIZE-1:0] sized;
    function int twice;
      return TWICE;
    endfunction
  endclass

  // The type parameter of the base class is the derived class.
  class Node extends Base #(Node);
    int value;
    function item_t self;
      item_t handle;
      handle = this;
      return handle;
    endfunction
  endclass

  Default d;
  Fixed f;
  Generic g3;
  Generic #(5) g5;
  Node n, m;

  initial begin
    d = new;
    f = new;
    g3 = new;
    g5 = new;
    n = new;

    `check($bits(d.item), 32)
    `check($bits(d.vec), 4)
    `check(d.twice(), 8)

    `check($bits(f.item), 8)
    `check($bits(f.vec), 12)
    `check($bits(f.value), 8)
    `check(f.twice(), 24)
    f.connect();
    `check(f.link == f, 1'b1)

    `check($bits(g3.item), 16)
    `check($bits(g3.vec), 3)
    `check($bits(g3.sized), 7)
    `check(g3.twice(), 6)

    `check($bits(g5.item), 16)
    `check($bits(g5.vec), 5)
    `check($bits(g5.sized), 11)
    `check(g5.twice(), 10)

    n.value = 9;
    m = n.self();
    `check(m.value, 9)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
