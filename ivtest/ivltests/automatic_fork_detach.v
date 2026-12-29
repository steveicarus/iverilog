// Check that processes created by fork-join_none and fork-join_any in an
// automatic task or class method can outlive the call that created them,
// and still read and write the variables of that call
// (IEEE 1800-2017 6.21 and 9.3.2).

class worker;
  int ticks;

  task start(int d);
    int step;
    step = d;
    fork
      repeat (3) begin
        #step ticks += 1;
      end
    join_none
  endtask
endclass

module test;

  reg failed = 0;

  int seen [1:3];
  int late_time = -1;
  int grandchild [1:2];
  int disabled_ran = 0;
  int sum = 0;
  int done = 0;

  // The arguments and locals of each call are separate.
  task automatic arg_persist(input int n);
    int v;
    v = n * 10;
    fork
      begin
        #1 v = v + n;
        #1 seen[n] = v;
      end
    join_none
  endtask

  // The task returns while one branch is still running.
  task automatic any_branch();
    fork
      #0;
      #10 late_time = $time;
    join_any
  endtask

  // A detached child of a detached child.
  task automatic nested(input int n);
    fork
      begin
        #1;
        fork
          #2 grandchild[n] = n + 100;
        join_none
      end
    join_none
  endtask

  task automatic disabled(input int n);
    fork
      #5 disabled_ran = n;
    join_none
    #1 disable fork;
  endtask

  // Reuse the contexts while earlier calls still have children.
  task automatic stress(input int n);
    int v;
    v = n;
    fork
      begin
        #(n % 7 + 1) sum += v;
        done += 1;
      end
    join_none
  endtask

  task automatic waiter(output int t);
    fork
      #3;
      #4;
    join_none
    wait fork;
    t = $time;
  endtask

  worker w1, w2;
  int wait_time;

  // disable fork and wait fork act on all the children of the calling
  // process, so these calls run in their own processes.
  initial disabled(9);
  initial waiter(wait_time);

  initial begin
    arg_persist(1);
    arg_persist(2);
    #1 arg_persist(3);
    any_branch();
    nested(1);
    nested(2);
    for (int i = 1; i <= 200; i++) begin
      stress(i);
      if (i % 13 == 0) #1;
    end
    w1 = new;
    w2 = new;
    w1.start(2);
    w2.start(3);
  end

  initial begin
    #40;
    if (seen[1] !== 11 || seen[2] !== 22 || seen[3] !== 33) begin
      $display("FAILED: arguments %0d %0d %0d", seen[1], seen[2], seen[3]);
      failed = 1;
    end
    if (late_time !== 11) begin
      $display("FAILED: join_any branch finished at %0d", late_time);
      failed = 1;
    end
    if (grandchild[1] !== 101 || grandchild[2] !== 102) begin
      $display("FAILED: grandchild %0d %0d", grandchild[1], grandchild[2]);
      failed = 1;
    end
    if (disabled_ran !== 0) begin
      $display("FAILED: disable fork did not stop the child");
      failed = 1;
    end
    if (sum !== 20100 || done !== 200) begin
      $display("FAILED: sum %0d done %0d", sum, done);
      failed = 1;
    end
    if (w1.ticks !== 3 || w2.ticks !== 3) begin
      $display("FAILED: ticks %0d %0d", w1.ticks, w2.ticks);
      failed = 1;
    end
    if (wait_time !== 4) begin
      $display("FAILED: wait fork returned at %0d", wait_time);
      failed = 1;
    end

    if (!failed)
      $display("PASSED");
  end

endmodule
