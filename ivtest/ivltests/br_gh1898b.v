// Check that each object has events of its own, and that code outside
// of the class can wait for the event of an object and trigger it through
// a handle.

module test;

  class C;
    event e;
    int woke;

    task wait_e();
      @e;
      woke += 1;
    endtask

    task wait_this_e();
      @(this.e) woke += 10;
    endtask

    function void trig();
      -> this.e;
    endfunction
  endclass

  C a = new;
  C b = new;
  int n;
  int always_count;
  logic x;
  bit failed;

  always @(a.e) always_count += 1;

  task check(int a_woke, int b_woke, int n_exp, int step);
    if (a.woke !== a_woke || b.woke !== b_woke || n !== n_exp) begin
      $display("FAILED step %0d: a.woke=%0d b.woke=%0d n=%0d", step,
               a.woke, b.woke, n);
      failed = 1;
    end
  endtask

  initial begin
    fork
      a.wait_e();
      b.wait_e();
      begin @(a.e) n += 1; end
      begin @(a.e); n += 10; end
      begin @(b.e) n += 100; end
    join_none
    #1 check(0, 0, 0, 1);

    // Only the processes that wait for the event of a wake up.
    -> a.e;
    #1 check(1, 0, 11, 2);

    // Nobody waits for the event of a now.
    a.trig();
    #1 check(1, 0, 11, 3);

    b.trig();
    #1 check(1, 1, 111, 4);

    // A trigger does not wake up a process that starts to wait later.
    -> a.e;
    fork
      a.wait_this_e();
    join_none
    #1 check(1, 1, 111, 5);
    -> a.e;
    #1 check(11, 1, 111, 6);

    // The event control of an assignment.
    fork
      x = @(b.e) 1'b1;
    join_none
    #1;
    if (x !== 1'bx) begin
      $display("FAILED: assignment did not wait");
      failed = 1;
    end
    -> b.e;
    #1;
    if (x !== 1'b1) begin
      $display("FAILED: assignment did not wake up");
      failed = 1;
    end

    // The always process woke up once for each trigger of the event of a.
    if (always_count !== 4) begin
      $display("FAILED: always_count=%0d", always_count);
      failed = 1;
    end

    if (!failed)
      $display("PASSED");
    $finish(0);
  end

endmodule
