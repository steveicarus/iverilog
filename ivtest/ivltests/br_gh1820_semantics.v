module test;
  integer calls = 0;
  integer result = 0;

  function integer condition(input integer value);
    calls = calls + 1;
    condition = value;
  endfunction

  task check(input integer value, expected);
    if (value !== expected) $fatal(1, "got %0d, expected %0d", value, expected);
  endtask

  initial begin
    unique if (condition(1)) result = 1;
    else if (condition(1)) result = 2;
    else if (condition(0)) result = 3;
    check(calls, 3);
    check(result, 1);

    calls = 0;
    unique0 if (condition(1)) result = 4;
    else if (condition(1)) result = 5;
    else result = 6;
    check(calls, 2);
    check(result, 4);

    calls = 0;
    priority if (condition(1)) result = 7;
    else if (condition(1)) result = 8;
    check(calls, 1);
    check(result, 7);

    unique if (1'bx) result = 9;
    else if (1'bz) result = 10;
    else if (2'bx1) result = 11;
    check(result, 11);

    unique0 if (0) result = 12;
    priority if (0) result = 13;
    unique if (0) result = 14; else ;
    unique if (1) result = 15; else if (1) result = 16; else ;
    check(result, 15);

    unique if (0) result = 17;
    else begin
      if (1) result = 18;
    end
    check(result, 18);

    unique if (0) result = 19;
    else unique if (0) result = 20;

    $display("BODY_DONE");
  end
endmodule
