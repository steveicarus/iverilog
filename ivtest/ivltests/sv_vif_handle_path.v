// Check that a virtual interface handle can be read through a chain of
// class properties (v = cfg.vif, cfg.vif == null), without copying the
// object that holds it to a variable first.
interface bus_if;
  logic [7:0] data;
endinterface

class cfg_c;
  virtual bus_if vif;
  static virtual bus_if svif;
endclass

class drv_c;
  cfg_c cfg;
  static cfg_c scfg;
  virtual bus_if v;

  function void grab();
    v = cfg.vif;
  endfunction

  function void grab_this();
    v = this.cfg.vif;
  endfunction

  function void grab_static();
    v = scfg.vif;
  endfunction

  function virtual bus_if get_vif();
    return cfg.vif;
  endfunction

  function bit is_null();
    return cfg.vif == null;
  endfunction

  function bit is_set();
    return null != this.cfg.vif;
  endfunction
endclass

class env_c;
  drv_c drv;
endclass

module test;
  bus_if b1();
  bus_if b2();
  cfg_c c;
  drv_c d;
  env_c e;
  virtual bus_if lv;
  bit pass = 1;

  task automatic show(input virtual bus_if x, input logic [7:0] exp);
    if (x.data !== exp) begin
      $display("FAILED: input argument %h, expected %h", x.data, exp);
      pass = 0;
    end
  endtask

  task automatic swap(ref virtual bus_if x, input virtual bus_if y);
    x = y;
  endtask

  initial begin
    b1.data = 8'h11;
    b2.data = 8'h22;
    c = new; d = new; e = new;
    d.cfg = c;
    e.drv = d;

    // A handle that is not set is null.
    if (d.is_null() !== 1'b1) begin $display("FAILED: is_null of unset"); pass = 0; end
    if (d.is_set() !== 1'b0) begin $display("FAILED: is_set of unset"); pass = 0; end
    if (e.drv.cfg.vif != null) begin $display("FAILED: module != null of unset"); pass = 0; end

    c.vif = b1;
    if (d.is_null() !== 1'b0) begin $display("FAILED: is_null of set"); pass = 0; end
    if (d.is_set() !== 1'b1) begin $display("FAILED: is_set of set"); pass = 0; end
    if (e.drv.cfg.vif == null) begin $display("FAILED: module == null of set"); pass = 0; end

    // Reads in class methods.
    d.grab();
    if (d.v.data !== 8'h11) begin $display("FAILED: grab %h", d.v.data); pass = 0; end
    d.v = null;
    d.grab_this();
    if (d.v.data !== 8'h11) begin $display("FAILED: grab_this %h", d.v.data); pass = 0; end
    lv = d.get_vif();
    if (lv.data !== 8'h11) begin $display("FAILED: get_vif %h", lv.data); pass = 0; end

    // A read in module code copies the handle: a later change of the
    // property does not change the copy.
    lv = e.drv.cfg.vif;
    c.vif = b2;
    if (lv.data !== 8'h11) begin $display("FAILED: copy %h", lv.data); pass = 0; end
    lv = e.drv.cfg.vif;
    if (lv.data !== 8'h22) begin $display("FAILED: module read %h", lv.data); pass = 0; end
    b2.data = 8'h23;
    if (lv.data !== 8'h23) begin $display("FAILED: through copy %h", lv.data); pass = 0; end

    // Into another class property.
    d.v = e.drv.cfg.vif;
    if (d.v.data !== 8'h23) begin $display("FAILED: to property %h", d.v.data); pass = 0; end

    // A static property in the chain, first in the middle, then last.
    drv_c::scfg = c;
    d.v = null;
    d.grab_static();
    if (d.v.data !== 8'h23) begin $display("FAILED: static middle %h", d.v.data); pass = 0; end
    cfg_c::svif = b1;
    lv = e.drv.cfg.svif;
    if (lv.data !== 8'h11) begin $display("FAILED: static last %h", lv.data); pass = 0; end

    // Subroutine arguments, input and ref.
    show(e.drv.cfg.vif, 8'h23);
    swap(e.drv.cfg.vif, b1);
    if (c.vif.data !== 8'h11) begin $display("FAILED: ref %h", c.vif.data); pass = 0; end

    if (pass) $display("PASSED");
  end
endmodule
