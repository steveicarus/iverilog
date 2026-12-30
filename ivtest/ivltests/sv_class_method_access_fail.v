// Local and protected class methods are not accessible outside the class hierarchy.

module test;

  class C;
    local function int secret();
      return 7;
    endfunction

    protected function int hidden();
      return 8;
    endfunction

    local task secret_task(output int v);
      v = 1;
    endtask

    protected task hidden_task(output int v);
      v = 2;
    endtask

    local function void hidden_void();
    endfunction

    function C next();
      return this;
    endfunction

    extern local function int ext_secret();
  endclass

  function int C::ext_secret();
    return 9;
  endfunction

  class Other;
    function int peek(C c);
      return c.secret();
    endfunction
  endclass

  class Derived extends C;
    function int bad_local();
      return secret();
    endfunction

    function int bad_super();
      return super.secret();
    endfunction
  endclass

  class ProtectedCtor;
    protected function new();
    endfunction
  endclass

  class Holder;
    C c;
  endclass

  C c;
  Other o;
  Derived d;
  Holder h;
  ProtectedCtor pc;
  int v;

  initial begin
    c = new;
    o = new;
    d = new;
    h = new;
    h.c = c;
    $display("%0d", c.secret());
    $display("%0d", c.hidden());
    c.secret_task(v);
    c.hidden_task(v);
    c.hidden_void();
    $display("%0d", c.ext_secret());
    $display("%0d", h.c.hidden());
    $display("%0d", c.next().secret());
    $display("%0d", o.peek(c));
    $display("%0d", d.bad_local());
    $display("%0d", d.bad_super());
    pc = new;
  end

endmodule
