// Check reads, writes and waits on members of an interface through a
// virtual interface that is reached through a chain of class properties
// (cfg.vif.data), without copying the handle to a variable first.
interface bus_if;
  logic       clk;
  logic [7:0] data;
  logic       valid;
  real        r;
  string      s;
endinterface

class cfg_c;
  virtual bus_if vif;
endclass

class drv_c;
  cfg_c cfg;
  static cfg_c scfg;

  function new(cfg_c c);
    cfg = c;
  endfunction

  task put(logic [7:0] v);
    cfg.vif.data = v;
    cfg.vif.data[0] = 1'b1;
    cfg.vif.valid <= 1'b1;
  endtask

  function logic [7:0] get();
    return cfg.vif.data;
  endfunction

  function logic [3:0] get_hi();
    return this.cfg.vif.data[7:4];
  endfunction

  task poke(logic [7:0] v);
    scfg.vif.data = v;
  endtask

  task run_phase();
    @(posedge cfg.vif.clk);
    cfg.vif.data = cfg.vif.data + 8'd1;
    wait (cfg.vif.valid == 1'b0);
    cfg.vif.data += 8'd16;
  endtask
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
  bit pass = 1;

  initial begin
    b1.clk = 1'b0;
    forever #5 b1.clk = ~b1.clk;
  end

  initial begin
    b1.data = 8'h00; b1.valid = 1'b0;
    b2.data = 8'h00; b2.valid = 1'b0;
    c = new;
    c.vif = b1;
    d = new(c);
    e = new;
    e.drv = d;

    // Writes and reads in class methods.
    d.put(8'h40);
    if (b1.data !== 8'h41) begin $display("FAILED: put %h", b1.data); pass = 0; end
    if (d.get() !== 8'h41) begin $display("FAILED: get %h", d.get()); pass = 0; end
    if (d.get_hi() !== 4'h4) begin $display("FAILED: get_hi %h", d.get_hi()); pass = 0; end
    if (b1.valid !== 1'b0) begin $display("FAILED: nonblocking write too early"); pass = 0; end
    #1;
    if (b1.valid !== 1'b1) begin $display("FAILED: nonblocking write %b", b1.valid); pass = 0; end

    // A chain of three class properties from module code.
    e.drv.cfg.vif.data = 8'h10;
    if (b1.data !== 8'h10) begin $display("FAILED: chain write %h", b1.data); pass = 0; end
    if (e.drv.cfg.vif.data !== 8'h10) begin $display("FAILED: chain read"); pass = 0; end
    e.drv.cfg.vif.data++;
    d.cfg.vif.r = 1.5;
    d.cfg.vif.s = "abc";
    if (b1.data !== 8'h11 || b1.r != 1.5 || b1.s != "abc") begin
      $display("FAILED: chain ++/real/string %h %f %s", b1.data, b1.r, b1.s); pass = 0;
    end
    if (d.cfg.vif.r != 1.5 || d.cfg.vif.s != "abc") begin
      $display("FAILED: chain real/string read"); pass = 0;
    end

    // The handle is read at each access.
    c.vif = b2;
    e.drv.cfg.vif.data = 8'h22;
    if (b2.data !== 8'h22 || b1.data !== 8'h11) begin
      $display("FAILED: redirect %h %h", b1.data, b2.data); pass = 0;
    end
    d.put(8'h50);
    if (b1.data !== 8'h11 || b2.data !== 8'h51) begin
      $display("FAILED: put after redirect %h %h", b1.data, b2.data); pass = 0;
    end
    #1;
    if (b2.valid !== 1'b1) begin $display("FAILED: redirect nonblocking"); pass = 0; end

    // A static class property in the chain.
    drv_c::scfg = new;
    drv_c::scfg.vif = b2;
    d.poke(8'h77);
    if (b2.data !== 8'h77) begin $display("FAILED: static chain %h", b2.data); pass = 0; end

    // Event control and wait through the chain (a driver run_phase).
    // The time is 2; the posedges of b1.clk are at 5, 15, ...
    c.vif = b1;
    b1.valid = 1'b1;
    b1.data = 8'h05;
    fork
      d.run_phase();
    join_none
    #4;
    if (b1.data !== 8'h06) begin $display("FAILED: posedge %h", b1.data); pass = 0; end
    #1 b1.valid = 1'b0;
    #1;
    if (b1.data !== 8'h16) begin $display("FAILED: wait %h", b1.data); pass = 0; end

    // An event control through the chain in module code.
    @(posedge e.drv.cfg.vif.clk);
    if ($time !== 15) begin $display("FAILED: module posedge at %0t", $time); pass = 0; end

    if (pass) $display("PASSED");
    $finish(0);
  end
endmodule
