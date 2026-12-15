// Check that a local virtual interface handle can not be read through a
// chain of class properties outside its class.
interface bus_if;
  logic [7:0] data;
endinterface

class cfg_c;
  local virtual bus_if vif;
endclass

class drv_c;
  cfg_c cfg;
endclass

module test;
  bus_if b1();
  drv_c d;
  virtual bus_if v;

  initial begin
    d = new;
    v = d.cfg.vif;
  end
endmodule
