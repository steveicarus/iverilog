// Check associative arrays of class handles and of virtual interfaces,
// including a static associative array in a parameterized class as used
// by uvm_config_db#(T)::set()/get().

interface bus_if;
  logic [7:0] data;
endinterface

class item;
  int v;
  function new(int x);
    v = x;
  endfunction
endclass

class config_db #(type T = int);
  static T m_db[string];

  static function void set(string name, T value);
    m_db[name] = value;
  endfunction

  static function bit get(string name, output T value);
    if (!m_db.exists(name))
      return 0;
    value = m_db[name];
    return 1;
  endfunction

  static function int count();
    return m_db.num();
  endfunction
endclass

module test;

  bit failed = 1'b0;

  `define check(val, exp) do \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d). expected %0h, got %0h", `__LINE__, \
               (exp), (val)); \
      failed = 1'b1; \
    end \
  while (0)

  bus_if drv_if();
  bus_if mon_if();

  item items[string];
  item by_id[int];
  item tmp;
  virtual bus_if vif;
  int n;

  initial begin
    items["one"] = new(1);
    items["two"] = new(2);
    tmp = items["two"];
    `check(tmp.v, 2);
    // A missing entry of a class type reads as null.
    tmp = items["three"];
    `check(tmp == null, 1'b1);
    `check(items.num(), 2);
    // Entries hold handles: the object is shared.
    by_id[7] = items["one"];
    tmp = by_id[7];
    tmp.v = 11;
    tmp = items["one"];
    `check(tmp.v, 11);
    items.delete("one");
    `check(items.num(), 1);
    tmp = by_id[7];
    `check(tmp.v, 11);

    config_db#(virtual bus_if)::set("env.drv", drv_if);
    config_db#(virtual bus_if)::set("env.mon", mon_if);
    drv_if.data = 8'h5a;
    mon_if.data = 8'ha5;
    `check(config_db#(virtual bus_if)::count(), 2);
    `check(config_db#(virtual bus_if)::get("env.drv", vif), 1'b1);
    `check(vif.data, 8'h5a);
    `check(config_db#(virtual bus_if)::get("env.mon", vif), 1'b1);
    `check(vif.data, 8'ha5);
    vif.data = 8'h3c;
    `check(mon_if.data, 8'h3c);
    `check(config_db#(virtual bus_if)::get("env.scb", vif), 1'b0);

    config_db#(int)::set("n_items", 7);
    `check(config_db#(int)::get("n_items", n), 1'b1);
    `check(n, 7);
    `check(config_db#(int)::count(), 1);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
