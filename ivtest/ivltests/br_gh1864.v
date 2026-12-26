// Check that a method can call the methods inherited from the base classes
// by name, and that they hide the subroutines in the enclosing scopes.

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): got %0d, expected %0d", `__LINE__, val, exp); \
      failed = 1'b1; \
    end

  int trace;

  // These must not be called by the methods below.
  function int value(); return -1; endfunction
  function int hidden(); return -2; endfunction
  task set_trace(int v); trace = -v; endtask

  // This one is not hidden.
  function int outer(); return 50; endfunction

  class A;
    function int deep(); return 7; endfunction
  endclass

  class B extends A;
    int v = 3;
    function int value(); return v; endfunction
    function int hidden(); return 1; endfunction
    function int add(int x, int y = 10); return v + x + y; endfunction
    function byte neg(); return -5; endfunction
    function string str(); return "base"; endfunction
    virtual function int kind(); return 1; endfunction
    static function int sfunc(int x); return x + 1; endfunction
    task set_trace(int v); trace = v; endtask
    static task set_strace(int v); trace = v; endtask
  endclass

  class C extends B;
    function int hidden(); return 2; endfunction

    function int in_body(); return value() + 1; endfunction
    function int own(); return hidden(); endfunction
    function int not_hidden(); return outer(); endfunction
    function int two_levels(); return deep(); endfunction
    function int args(); return add(1) + add(.y(2), .x(1)); endfunction
    function int sign(); return neg(); endfunction
    function string text(); return {str(), "!"}; endfunction
    function int dispatch(); return kind(); endfunction
    function int in_block();
      begin : blk
        int k;
        k = value();
        if (value() == 3) k += value();
        return k;
      end
    endfunction
    static function int from_static(); return sfunc(4); endfunction
    static task task_from_static(); set_strace(8); endtask
    task as_statement(); void'(value()); set_trace(9); endtask

    extern function int out_of_body();
    extern function string out_of_body_str();
    extern task out_of_body_task();
  endclass

  function int C::out_of_body(); return value() * 2; endfunction
  function string C::out_of_body_str(); return str(); endfunction
  task C::out_of_body_task(); set_trace(value()); endtask

  class D extends C;
    virtual function int kind(); return 2; endfunction
  endclass

  // The base class depends on a parameter.
  class P #(int W = 8);
    function int width(); return W; endfunction
  endclass

  class Q extends P #(12);
    function int get(); return width(); endfunction
  endclass

  C c;
  D d;
  Q q;

  initial begin
    c = new;
    d = new;
    q = new;

    `check(c.in_body(), 4)
    `check(c.own(), 2)
    `check(c.not_hidden(), 50)
    `check(c.two_levels(), 7)
    `check(c.args(), 20)
    `check(c.sign(), -5)
    `check(c.in_block(), 6)
    `check(c.dispatch(), 1)
    `check(d.dispatch(), 2)
    `check(d.in_body(), 4)
    `check(C::from_static(), 5)
    `check(c.out_of_body(), 6)
    `check(q.get(), 12)

    if (c.text() != "base!" || c.out_of_body_str() != "base") begin
      $display("FAILED: got %s and %s", c.text(), c.out_of_body_str());
      failed = 1'b1;
    end

    C::task_from_static();
    `check(trace, 8)
    c.as_statement();
    `check(trace, 9)
    c.out_of_body_task();
    `check(trace, 3)

    if (!failed) $display("PASSED");
  end

endmodule
