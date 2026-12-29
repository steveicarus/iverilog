// GitHub issue #1466: The non-ANSI ports of tasks and functions can also have a
// variable declaration. This was an error for ports with unpacked dimensions.

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %0d, got %0d", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  reg [7:0] c[0:2];

  task check_task;
    input [7:0] x[0:2];
    input [7:0] y;
    reg [7:0] x[0:2];
    begin
      `check(x[0], 8'd10)
      `check(x[2], 8'd12)
      `check(y, 8'd13)
    end
  endtask

  function [7:0] sum;
    input [7:0] x[0:2];
    reg [7:0] x[0:2];
    sum = x[0] + x[1] + x[2];
  endfunction

  initial begin
    c[0] = 8'd10;
    c[1] = 8'd11;
    c[2] = 8'd12;

    check_task(c, 8'd13);
    `check(sum(c), 8'd33)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
