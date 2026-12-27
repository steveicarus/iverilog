// Check automatic variables of static blocks that are used by the processes
// of a fork, including detached forks (IEEE 1800-2017 6.21 and 9.3.2).

module test;

  reg failed = 0;

  int seen;
  int j, m, q;
  int wait_vals [1:3];
  int wait_time;
  int disable_sum;
  int any_vals [1:3];
  int any_time;
  int dep_vals [1:3];
  int block_vals [0:2];
  int join_val;

  // A detached process shares the variable with the block.
  initial begin
    automatic int value = 1;
    fork
      #1 seen = value;
    join_none
    value = 5;
  end

  // Every fork block entry gets its own variable, and wait fork waits for
  // the detached processes.
  initial begin
    for (j = 1; j <= 3; ++j)
      fork
        automatic int k = j;
        #k wait_vals[k] = k * 10;
      join_none
    wait fork;
    wait_time = $time;
  end

  // disable fork terminates the detached processes.
  initial begin
    for (m = 1; m <= 3; ++m)
      fork
        automatic int k = m;
        #(k * 2) disable_sum += k;
      join_none
    #3 disable fork;
  end

  // join_any returns while the other process still uses the variable.
  initial begin
    for (int i = 1; i <= 3; ++i)
      fork
        automatic int k = i;
        #k any_vals[k] = k;
        #(k + 5) any_vals[k] = any_vals[k] + 100;
      join_any
    any_time = $time;
  end

  // An initializer can use a previous variable of the same fork block.
  initial begin
    for (int i = 1; i <= 3; ++i)
      fork
        automatic int a = i;
        automatic int b = a * 10;
        #a dep_vals[a] = b;
      join_none
  end

  // A sequential block of a loop gets its own variable for each iteration.
  initial begin
    for (q = 0; q < 3; q++) begin : blk
      automatic int k = q;
      fork
        #(k + 1) block_vals[k] = k + 1;
      join_none
    end
  end

  initial begin
    fork
      automatic int k = 7;
      join_val = k;
    join
  end

  initial begin
    #50;
    if (seen !== 5) begin
      $display("FAILED: detached process saw %0d", seen);
      failed = 1;
    end
    if (wait_vals[1] !== 10 || wait_vals[2] !== 20 || wait_vals[3] !== 30 ||
        wait_time !== 3) begin
      $display("FAILED: wait fork %0d %0d %0d at %0d", wait_vals[1],
               wait_vals[2], wait_vals[3], wait_time);
      failed = 1;
    end
    if (disable_sum !== 1) begin
      $display("FAILED: disable fork sum %0d", disable_sum);
      failed = 1;
    end
    if (any_vals[1] !== 101 || any_vals[2] !== 102 || any_vals[3] !== 103 ||
        any_time !== 6) begin
      $display("FAILED: join_any %0d %0d %0d at %0d", any_vals[1],
               any_vals[2], any_vals[3], any_time);
      failed = 1;
    end
    if (dep_vals[1] !== 10 || dep_vals[2] !== 20 || dep_vals[3] !== 30) begin
      $display("FAILED: dependent initializers %0d %0d %0d", dep_vals[1],
               dep_vals[2], dep_vals[3]);
      failed = 1;
    end
    if (block_vals[0] !== 1 || block_vals[1] !== 2 || block_vals[2] !== 3) begin
      $display("FAILED: loop block %0d %0d %0d", block_vals[0],
               block_vals[1], block_vals[2]);
      failed = 1;
    end
    if (join_val !== 7) begin
      $display("FAILED: fork join %0d", join_val);
      failed = 1;
    end
    if (!failed)
      $display("PASSED");
  end

endmodule
