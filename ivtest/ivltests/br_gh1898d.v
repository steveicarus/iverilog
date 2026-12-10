// Check that a static event of a class is shared by all the objects of
// the class, and by the classes that are derived from it.

module test;

  class C;
    static event se;
    event e;
    int woke;

    task wait_se();
      @se woke += 1;
    endtask

    task wait_e();
      @e woke += 100;
    endtask

    function void trig_se();
      -> se;
    endfunction

    static function void strig();
      -> se;
    endfunction
  endclass

  class D extends C;
    task wait_base_se();
      @(se) woke += 10;
    endtask
  endclass

  C a, b;
  D d;
  int n;
  bit failed;

  initial begin
    a = new;
    b = new;
    d = new;
    fork
      a.wait_se();
      b.wait_se();
      d.wait_base_se();
      a.wait_e();
      begin @(a.se) n += 1; end
    join_none

    #1 b.trig_se();
    #1;
    if (a.woke !== 1 || b.woke !== 1 || d.woke !== 10 || n !== 1) begin
      $display("FAILED 1: a.woke=%0d b.woke=%0d d.woke=%0d n=%0d",
               a.woke, b.woke, d.woke, n);
      failed = 1;
    end

    fork
      b.wait_se();
      begin @(d.se) n += 10; end
    join_none
    #1 -> a.se;
    #1;
    if (b.woke !== 2 || n !== 11) begin
      $display("FAILED 2: b.woke=%0d n=%0d", b.woke, n);
      failed = 1;
    end

    fork
      b.wait_se();
    join_none
    #1 C::strig();
    #1;
    if (b.woke !== 3) begin
      $display("FAILED 3: b.woke=%0d", b.woke);
      failed = 1;
    end

    // The static event is not the event of the object.
    if (a.woke !== 1) begin
      $display("FAILED 4: a.woke=%0d", a.woke);
      failed = 1;
    end

    if (!failed)
      $display("PASSED");
    $finish(0);
  end

endmodule
