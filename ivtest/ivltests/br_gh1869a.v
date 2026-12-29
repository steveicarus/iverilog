// GitHub issue #1869: The types, enum constants, parameters and static
// properties of a base class can be used by name in a derived class. They hide
// the names in the scopes around the class.

package pkg;
  typedef logic [29:0] word_t;
  localparam int WIDTH = 30;
endpackage

module test;

  import pkg::*;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %0d, got %0d", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  typedef byte item_t;
  localparam int COUNT = 1;

  class Handle;
    int value;
  endclass

  class Base;
    typedef Handle handle_t;
    typedef logic [19:0] item_t;
    typedef logic [5:0] word_t;
    typedef enum logic [2:0] {READ = 3'd2, WRITE = 3'd5} op_t;
    typedef struct packed {
      logic [3:0] hi;
      logic [3:0] lo;
    } pair_t;
    localparam int COUNT = 4;
    localparam int WIDTH = 6;
    localparam int DEPTH = 9;
    static int total = 10;
    protected static int hidden = 20;
  endclass

  class Middle extends Base;
    localparam int DEPTH = 3;
  endclass

  class Derived extends Middle;
    handle_t handle;
    item_t item;
    word_t word;
    op_t op = WRITE;
    item_t list [COUNT];
    logic [WIDTH-1:0] bits;

    function int count(int extra = COUNT);
      return COUNT * 10 + extra;
    endfunction

    function int depth;
      return DEPTH;
    endfunction

    // The name of a local variable or an argument hides the inherited name.
    function int argument(int DEPTH);
      int COUNT;
      COUNT = 7;
      return COUNT + DEPTH;
    endfunction

    function op_t next(op_t from);
      op_t to;
      case (from)
        READ: to = WRITE;
        default: to = op_t'(2);
      endcase
      return to;
    endfunction

    extern function pair_t swap(pair_t from);

    static function int add(int value);
      total = total + value;
      hidden += 1;
      return total + hidden;
    endfunction
  endclass

  function Derived::pair_t Derived::swap(pair_t from);
    pair_t to;
    to = '{hi: from.lo, lo: from.hi};
    return to;
  endfunction

  // The base class can be declared later.
  typedef class Late;

  class Early extends Late;
    late_t value;
    function int get;
      return LATE;
    endfunction
  endclass

  class Late;
    typedef logic [10:0] late_t;
    localparam int LATE = 11;
  endclass

  Derived d;
  Early e;
  Handle handle;

  initial begin
    d = new;
    e = new;
    handle = new;
    handle.value = 3;
    d.handle = handle;
    handle = null;
    handle = d.handle;

    `check(handle.value, 3)
    `check($bits(d.item), 20)
    `check($bits(d.word), 6)
    `check($bits(d.bits), 6)
    `check($bits(d.list), 80)
    `check(d.op, 3'd5)
    `check(d.count(), 44)
    `check(d.count(1), 41)
    `check(d.depth(), 3)
    `check(d.argument(8), 15)
    `check(d.next(d.op), 3'd2)
    `check(d.next(Derived::READ), 3'd5)
    `check(d.swap(8'h12), 8'h21)
    `check(Derived::add(5), 36)
    `check(Base::total, 15)
    `check($bits(e.value), 11)
    `check(e.get(), 11)

    // The names outside of the class do not change.
    `check($bits(item_t), 8)
    `check($bits(word_t), 30)
    `check(COUNT, 1)
    `check(WIDTH, 30)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
