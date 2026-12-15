// Check reads, writes and waits on members of an interface through an
// element of a fixed size array of virtual interfaces that is a class
// property.
interface bus_if;
  logic       clk;
  logic [7:0] data;
endinterface

class env;
  virtual bus_if va[2];
  virtual bus_if vr[3:1];
  virtual bus_if vm[0:1][1:3];
  static virtual bus_if sva[2];

  task put(int k, logic [7:0] v);
    va[k].data = v;
  endtask

  function logic [7:0] get(int k);
    return va[k].data;
  endfunction

  task put_nb(int k, logic [7:0] v);
    va[k].data <= v;
  endtask

  task wait_clk(int k);
    @(posedge va[k].clk);
  endtask
endclass

module test;
  bus_if b0();
  bus_if b1();
  bus_if b2();
  env e;
  time t_seen;
  bit pass = 1;

  initial begin
    b0.data = 8'h00; b1.data = 8'h00; b2.data = 8'h00;
    b0.clk = 1'b0; b1.clk = 1'b0; b2.clk = 1'b0;
    e = new;
    e.va[0] = b0;
    e.va[1] = b1;

    // Elements selected by a variable index in class methods.
    e.put(0, 8'h10);
    e.put(1, 8'h11);
    if (b0.data !== 8'h10 || b1.data !== 8'h11) begin
      $display("FAILED: put %h %h", b0.data, b1.data); pass = 0;
    end
    if (e.get(0) !== 8'h10 || e.get(1) !== 8'h11) begin
      $display("FAILED: get %h %h", e.get(0), e.get(1)); pass = 0;
    end

    // Elements selected by a constant index in module code.
    e.va[1].data = 8'h21;
    if (b1.data !== 8'h21 || e.va[0].data !== 8'h10) begin
      $display("FAILED: module access %h %h", b1.data, e.va[0].data); pass = 0;
    end
    e.va[0].data[7] = 1'b1;
    if (b0.data !== 8'h90) begin $display("FAILED: bit select %h", b0.data); pass = 0; end

    // A descending range and two dimensions.
    e.vr[3] = b2;
    e.vr[1] = b0;
    e.vr[3].data = 8'h33;
    e.vr[1].data = 8'h31;
    if (b2.data !== 8'h33 || b0.data !== 8'h31) begin
      $display("FAILED: descending range %h %h", b2.data, b0.data); pass = 0;
    end
    e.vm[1][2] = b1;
    e.vm[1][2].data = 8'h44;
    if (b1.data !== 8'h44) begin $display("FAILED: two dimensions %h", b1.data); pass = 0; end

    // A static array property.
    env::sva[1] = b2;
    e.sva[1].data = 8'h55;
    if (b2.data !== 8'h55) begin $display("FAILED: static %h", b2.data); pass = 0; end

    // The element is read at each access.
    e.va[0] = b2;
    e.put(0, 8'h66);
    if (b0.data !== 8'h31 || b2.data !== 8'h66) begin
      $display("FAILED: new element %h %h", b0.data, b2.data); pass = 0;
    end

    // Nonblocking write.
    e.put_nb(1, 8'h77);
    if (b1.data !== 8'h44) begin $display("FAILED: nonblocking too early"); pass = 0; end
    #1;
    if (b1.data !== 8'h77) begin $display("FAILED: nonblocking %h", b1.data); pass = 0; end

    // Event control through an element.
    fork
      begin
        e.wait_clk(1);
        t_seen = $time;
      end
    join_none
    #2 b1.clk = 1'b1;
    #1;
    if (t_seen !== 3) begin $display("FAILED: posedge at %0t", t_seen); pass = 0; end

    if (pass) $display("PASSED");
  end
endmodule
