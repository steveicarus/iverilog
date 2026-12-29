// Check wait() on class handle expressions inside class virtual/non-virtual
// tasks and automatic module tasks (GitHub issue #2091).

class Base;
  logic [2:0] m = 3'h6;
  logic ready = 1'b1;

  virtual function logic [2:0] rd();
    return '0;
  endfunction

  virtual task wait_ready(Base h_opt, Base h_act);
    wait(h_opt == null || h_opt.ready);
    wait(h_act != null && h_act.ready);
  endtask

  task wait_nonvirt(Base h_opt);
    wait(h_opt == null || h_opt.ready);
  endtask
endclass

class Der extends Base;
  virtual function logic [2:0] rd();
    return m;
  endfunction
endclass

module test;
  Base opt_h, h;

  task automatic wait_mod_task(Base h_opt);
    wait(h_opt == null || h_opt.ready);
  endtask

  initial begin
    begin
      Der d;
      d = new();
      h = d;
    end

    h.wait_ready(opt_h, h);
    h.wait_nonvirt(h);
    wait_mod_task(h);

    if (h.rd() === 3'h6)
      $display("PASSED");
    else
      $display("FAILED: got %h, expected 6", h.rd());
  end
endmodule
