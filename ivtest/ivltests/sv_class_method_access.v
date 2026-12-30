// Local and protected class methods are accessible in their class hierarchy.

module test;

  class Base;
    protected int x;

    local function int secret();
      return 7;
    endfunction

    protected function int hidden();
      return 8;
    endfunction

    function int public_value();
      return secret() + hidden();
    endfunction

    function int value();
      return x;
    endfunction

    function int other_local(Base to);
      return to.secret();
    endfunction

    protected function int call_local();
      return secret();
    endfunction

    protected task hidden_task(output int v);
      v = 9;
    endtask

    task run_hidden_task(output int v);
      hidden_task(v);
    endtask

    protected function new();
      x = 3;
    endfunction
  endclass

  class Derived extends Base;
    function new();
      super.new();
    endfunction

    function int check_protected();
      Base other = new;
      return hidden() + super.hidden() + other.hidden() + this.public_value();
    endfunction

    function int check_inherited_local();
      return call_local();
    endfunction

    local function int own_secret();
      return 5;
    endfunction

    function int check_own_local();
      return own_secret();
    endfunction
  endclass

  class ImplicitDerived extends Base;
  endclass

  class Ext;
    extern local function int ext_secret();
    extern protected task ext_task(output int v);

    function int public_value();
      return ext_secret();
    endfunction

    task run_ext_task(output int v);
      ext_task(v);
    endtask
  endclass

  function int Ext::ext_secret();
    return 21;
  endfunction

  task Ext::ext_task(output int v);
    v = 23;
  endtask

  class LocalCtor;
    int x;

    local function new();
      x = 5;
    endfunction

    static function LocalCtor make();
      LocalCtor tmp = new;
      return tmp;
    endfunction
  endclass

  Derived d;
  ImplicitDerived id;
  Ext e;
  LocalCtor lc;
  int v;

  initial begin
    d = new;
    id = new;
    e = new;
    lc = LocalCtor::make();
    d.run_hidden_task(v);
    if (d.check_protected() == 39 && d.check_inherited_local() == 7 &&
        d.check_own_local() == 5 && d.other_local(d) == 7 &&
        id.value() == 3 && e.public_value() == 21 &&
        v == 9 && lc.x == 5) begin
      e.run_ext_task(v);
      if (v == 23)
        $display("PASSED");
      else
        $display("FAILED");
    end else
      $display("FAILED");
  end

endmodule
