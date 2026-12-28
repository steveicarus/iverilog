module test;
  reg [1:0] select = 3;
  integer result;
  event changed;
  reg ready = 0;
  reg no_wait = 1;
  reg event_resumed = 0, wait_resumed = 0, fork_resumed = 0;

  always_comb begin
    unique if (select == 0) result = 10;
    else if (select == 1) result = 20;
  end

  task automatic no_match;
    priority if (0) ;
  endtask

  function integer no_match_function;
    unique if (0) no_match_function = 1;
    no_match_function = 0;
  endfunction

  initial begin
    #0;
    select <= 1;
    #1;
    if (result !== 20) $fatal(1, "NBA settling failed");
  end

  initial begin
    no_match();
    result = no_match_function();
    @(changed);
    event_resumed = 1;
  end
  initial begin
    #0;
    -> changed;
  end

  initial begin
    priority if (0) ;
    wait (ready);
    wait_resumed = 1;
  end
  initial begin
    #0;
    ready = 1;
  end

  initial begin
    priority if (0) ;
    fork #0; join_none
    wait fork;
    fork_resumed = 1;
  end

  initial begin
    priority if (0) ;
    wait (no_wait);
    #0;
    $display("BODY_DONE");
    #1;
    if (!(event_resumed && wait_resumed && fork_resumed))
      $fatal(1, "a suspended process did not resume");
    $display("PASSED");
  end

  initial begin : parallel_block
    #2;
    fork
      begin
        priority if (0) ;
      end
      begin
        priority if (0) ;
        @(changed);
      end
      begin
        #0;
        -> changed;
      end
    join
    $display("NAMED_FORK_DONE");
  end

  task automatic parallel_task;
    fork
      begin
        unique if (0) ;
      end
      begin
        unique if (0) ;
        @(changed);
      end
      begin
        #0;
        -> changed;
      end
    join
    $display("TASK_FORK_DONE");
  endtask
  initial begin
    #3;
    parallel_task();
    #1;
  end
endmodule
