// Check that the variable initializations of an automatic task and of a
// fork block in an automatic task are executed before the processes of the
// fork are started (IEEE 1800-2017 6.21 and 9.3.2).

module test;

  reg failed = 0;

  int body_time;
  int block_vals [1:3];
  int named_val;

  // The body of the task is just a fork.
  task automatic body_fork(input int d);
    int step = d;
    fork
      #step body_time = $time;
    join
  endtask

  // The fork block declares and initializes its own variable.
  task automatic block_decl();
    for (int j = 1; j <= 3; ++j)
      fork
        automatic int k = j;
        #k block_vals[k] = k * 10;
      join
  endtask

  // The task variable is initialized before the variable of the fork.
  task automatic nested_init(input int d);
    int a = d;
    fork : named
      int b = a + 1;
      named_val = b;
    join
  endtask

  initial begin
    body_fork(2);
    if (body_time !== 2) begin
      $display("FAILED: task body fork finished at %0d", body_time);
      failed = 1;
    end

    block_decl();
    if ($time !== 8 || block_vals[1] !== 10 || block_vals[2] !== 20 ||
        block_vals[3] !== 30) begin
      $display("FAILED: fork block %0d %0d %0d at %0t", block_vals[1],
               block_vals[2], block_vals[3], $time);
      failed = 1;
    end

    nested_init(4);
    if (named_val !== 5) begin
      $display("FAILED: named fork %0d", named_val);
      failed = 1;
    end

    if (!failed)
      $display("PASSED");
  end

endmodule
