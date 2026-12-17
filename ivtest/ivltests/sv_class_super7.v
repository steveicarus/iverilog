// Check that `super` method and property accesses resolve when nested inside
// begin/end blocks that declare local variables (issue #1865).

module test;

  class B;
    int x = 10;
    int log_val = 0;
    int calls = 0;

    virtual function void bump();
      calls = calls + 1;
    endfunction

    virtual task set_log(input int v);
      log_val = v;
    endtask

    virtual function int compute(input int v);
      return x + v;
    endfunction
  endclass

  class D extends B;
    int x = 99;

    function void bump();
      begin
        int tmp = 1;
        super.bump();
        calls = calls + tmp;
      end
    endfunction

    task set_log(input int v);
      begin
        int offset = 5;
        super.set_log(v + offset);
      end
    endtask

    function int compute(input int v);
      begin
        int local_a = 3;
        begin
          int local_b = 4;
          super.x = super.x + local_a;
          return super.compute(v + local_b);
        end
      end
    endfunction
  endclass

  D d;
  int res;

  initial begin
    d = new;

    d.bump();
    if (d.calls !== 2) begin
      $display("FAILED: calls=%0d, expected 2", d.calls);
      $finish;
    end

    d.set_log(20);
    if (d.log_val !== 25) begin
      $display("FAILED: log_val=%0d, expected 25", d.log_val);
      $finish;
    end

    res = d.compute(2);
    if (res !== 19 || d.x !== 99) begin
      $display("FAILED: res=%0d d.x=%0d, expected 19 and 99", res, d.x);
      $finish;
    end

    $display("PASSED");
  end

endmodule
