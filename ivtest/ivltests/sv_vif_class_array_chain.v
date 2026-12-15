// Check reads, writes and waits on members of an interface through an
// element of an array of virtual interfaces that is reached through a
// chain of class properties (cfg.va[k].data).
interface bus_if;
  logic       clk;
  logic [7:0] data;
endinterface

class cfg_c;
  virtual bus_if va[2];
  virtual bus_if vm[0:1][1:2];
endclass

class drv_c;
  cfg_c cfg;
  static cfg_c scfg;

  function new(cfg_c c);
    cfg = c;
  endfunction

  task put(int k, logic [7:0] v);
    cfg.va[k].data = v;
    this.cfg.va[k].data[0] = 1'b1;
  endtask

  function logic [7:0] get(int k);
    return cfg.va[k].data;
  endfunction

  task put_nb(int k, logic [7:0] v);
    cfg.va[k].data <= v;
  endtask

  task wait_clk(int k);
    @(posedge cfg.va[k].clk);
  endtask

  task spoke(int k, logic [7:0] v);
    scfg.va[k].data = v;
  endtask
endclass

class env_c;
  drv_c drv;
endclass

module test;
  bus_if b0();
  bus_if b1();
  cfg_c c;
  drv_c d;
  env_c e;
  time t_seen;
  bit pass = 1;

  initial begin
    b0.data = 8'h00; b1.data = 8'h00;
    b0.clk = 1'b0; b1.clk = 1'b0;
    c = new;
    c.va[0] = b0;
    c.va[1] = b1;
    c.vm[1][2] = b1;
    d = new(c);
    drv_c::scfg = c;
    e = new;
    e.drv = d;

    // Variable indices in class methods.
    d.put(0, 8'h10);
    d.put(1, 8'h20);
    if (b0.data !== 8'h11 || b1.data !== 8'h21) begin
      $display("FAILED: put %h %h", b0.data, b1.data); pass = 0;
    end
    if (d.get(0) !== 8'h11 || d.get(1) !== 8'h21) begin
      $display("FAILED: get %h %h", d.get(0), d.get(1)); pass = 0;
    end

    // Constant indices in module code, through one and two objects.
    d.cfg.va[1].data = 8'h31;
    e.drv.cfg.va[0].data = 8'h41;
    if (b1.data !== 8'h31 || b0.data !== 8'h41) begin
      $display("FAILED: module access %h %h", b0.data, b1.data); pass = 0;
    end
    if (e.drv.cfg.va[1].data !== 8'h31) begin
      $display("FAILED: module read %h", e.drv.cfg.va[1].data); pass = 0;
    end
    e.drv.cfg.va[1].data[7] = 1'b1;
    if (b1.data !== 8'hb1) begin $display("FAILED: bit select %h", b1.data); pass = 0; end

    // Two dimensions, and a static class property at the start.
    e.drv.cfg.vm[1][2].data = 8'h55;
    if (b1.data !== 8'h55) begin $display("FAILED: two dimensions %h", b1.data); pass = 0; end
    d.spoke(0, 8'h66);
    drv_c::scfg.va[1].data = 8'h77;
    if (b0.data !== 8'h66 || b1.data !== 8'h77) begin
      $display("FAILED: static %h %h", b0.data, b1.data); pass = 0;
    end

    // The element is read at each access.
    c.va[0] = b1;
    d.put(0, 8'h80);
    if (b1.data !== 8'h81 || b0.data !== 8'h66) begin
      $display("FAILED: new element %h %h", b0.data, b1.data); pass = 0;
    end

    // Nonblocking write.
    d.put_nb(0, 8'h99);
    if (b1.data !== 8'h81) begin $display("FAILED: nonblocking too early"); pass = 0; end
    #1;
    if (b1.data !== 8'h99) begin $display("FAILED: nonblocking %h", b1.data); pass = 0; end

    // Event control through an element.
    fork
      begin
        d.wait_clk(1);
        t_seen = $time;
      end
    join_none
    #2 b1.clk = 1'b1;
    #1;
    if (t_seen !== 3) begin $display("FAILED: posedge at %0t", t_seen); pass = 0; end

    if (pass) $display("PASSED");
  end
endmodule
