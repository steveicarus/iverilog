// GitHub issue #1888: Check that a child process that was created by a
// join_none or join_any can be disabled by name, while the process that
// created it runs a task or a block, or while it waits for the child.

`timescale 1ns/1ns

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %0d, got %0d", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  // Each process uses its own variable.
  int count[6];

  // The number of processes that are finished.
  int finished = 0;

  task busy;
    #20 count[0] += 1;
  endtask

  // The process is in a task.
  initial begin
    fork : fork_0
      #10 count[0] += 100;
    join_none
    busy;
    `check($time, 20)
    `check(count[0], 1)
    finished += 1;
  end

  initial #5 disable fork_0;

  // The process is in a block, one of the children is in a task.
  task slow;
    #50 count[1] += 100;
  endtask

  initial begin
    fork : fork_1
      slow;
      #60 count[1] += 100;
      #2 count[1] += 1;
    join_none
    begin : block
      int unused;
      #20;
    end
    `check($time, 20)
    `check(count[1], 1)
    wait fork;
    `check($time, 20)
    finished += 1;
  end

  initial #5 disable fork_1;

  // The process waits for the child.
  initial begin
    fork : fork_2
      #10 count[2] += 100;
    join_none
    wait fork;
    `check($time, 5)
    `check(count[2], 0)
    finished += 1;
  end

  initial #5 disable fork_2;

  // The process waits for the child in a task.
  task wait_children;
    wait fork;
  endtask

  initial begin
    fork : fork_3
      #10 count[3] += 100;
    join_none
    wait_children;
    `check($time, 5)
    `check(count[3], 0)
    finished += 1;
  end

  initial #5 disable fork_3;

  // The child disables itself.
  initial begin
    fork : fork_4
      begin
        #5 disable fork_4;
        count[4] += 100;
      end
    join_none
    wait fork;
    `check($time, 5)
    `check(count[4], 0)
    finished += 1;
  end

  // The waiting task is disabled. The child still belongs to the process.
  task wait_disabled;
    wait fork;
  endtask

  initial begin
    fork
      #15 count[5] += 1;
    join_none
    wait_disabled;
    `check($time, 5)
    `check(count[5], 0)
    wait fork;
    `check($time, 15)
    `check(count[5], 1)
    finished += 1;
  end

  initial #5 disable wait_disabled;

  initial begin
    #40;
    `check(finished, 6)
    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
