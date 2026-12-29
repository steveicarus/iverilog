// GitHub issue #1888: A task call and a named block are not a new process.
// Check that `wait fork` and `disable fork` in a task, a function or a block
// use the children of the process, and that a child that is created in a task
// or a block is a child of the process.

`timescale 1ns/1ns

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %0d, got %0d", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  task wait_children;
    wait fork;
  endtask

  task stop_children;
    disable fork;
  endtask

  function void stop_in_function;
    disable fork;
  endfunction

  // The wait is two calls and two blocks away from the process.
  task outer;
    begin : outer_block
      int unused;
      inner;
    end
  endtask

  task inner;
    begin : inner_block
      int unused;
      wait fork;
    end
  endtask

  task automatic recursive(input int depth);
    if (depth > 0) begin
      recursive(depth - 1);
    end else begin
      wait fork;
    end
  endtask

  // Each process uses its own variables.
  int count[9];

  // The number of processes that are finished.
  int finished = 0;

  // Wait for the children of the process.
  initial begin
    fork
      #3 count[0] += 1;
      #5 count[0] += 1;
    join_none
    #1 wait_children;
    `check($time, 5)
    `check(count[0], 2)
    fork
      #2 count[0] += 1;
    join_none
    begin : block_1
      int unused;
      wait fork;
    end
    `check($time, 7)
    `check(count[0], 3)
    fork
      #2 count[0] += 1;
    join_none
    outer;
    `check($time, 9)
    `check(count[0], 4)
    fork
      #2 count[0] += 1;
    join_none
    recursive(3);
    `check($time, 11)
    `check(count[0], 5)
    // There is nothing to wait for.
    outer;
    `check($time, 11)
    finished += 1;
  end

  // Stop the children of the process.
  initial begin
    fork
      #3 count[1] += 1;
    join_none
    #1 stop_children;
    fork
      #3 count[1] += 1;
    join_none
    #1 stop_in_function;
    fork
      #3 count[1] += 1;
    join_none
    #1;
    begin : block_2
      int unused;
      disable fork;
    end
    wait fork;
    `check($time, 3)
    #10;
    `check(count[1], 0)
    finished += 1;
  end

  task start_2;
    fork
      #5 count[2] += 1;
    join_none
  endtask

  task start_3;
    fork
      #5 count[3] += 1;
    join_none
  endtask

  // A child that is created in a task is a child of the caller.
  initial begin
    start_2;
    #1 wait fork;
    `check($time, 5)
    `check(count[2], 1)
    finished += 1;
  end

  initial begin
    start_3;
    #1 disable fork;
    #9;
    `check(count[3], 0)
    begin : block_3
      int unused;
      fork
        #1 count[3] += 1;
        #4 count[3] += 1;
      join_any
    end
    `check($time, 11)
    `check(count[3], 1)
    wait fork;
    `check($time, 14)
    `check(count[3], 2)
    finished += 1;
  end

  // Each branch of a fork is a new process with its own children.
  initial begin
    fork
      #30 count[4] += 1;
    join_none
    fork
      begin
        fork
          #5 count[5] += 1;
        join_none
        wait_children;
        `check($time, 5)
        `check(count[5], 1)
      end
      begin
        fork
          #8 count[6] += 1;
        join_none
        #1 stop_children;
      end
    join
    `check($time, 5)
    `check(count[4], 0)
    wait_children;
    `check($time, 30)
    `check(count[4], 1)
    `check(count[6], 0)
    finished += 1;
  end

  // Stop a child that is waiting for its own children in a task.
  initial begin
    fork
      begin
        fork
          #5 count[7] += 1;
        join_none
        outer;
        count[8] += 1;
      end
    join_none
    #2 stop_children;
    #10;
    `check(count[7], 0)
    `check(count[8], 0)
    finished += 1;
  end

  initial begin
    #40;
    `check(finished, 6)
    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
