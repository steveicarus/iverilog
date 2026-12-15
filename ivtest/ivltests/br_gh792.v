// Check an associative array with a wildcard index type (issue #792,
// IEEE 1800-2017 7.8.1): any integral index, ordered by value.

module test;

  bit failed = 1'b0;

  `define check(val, exp) do \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d). expected %0h, got %0h", `__LINE__, \
               (exp), (val)); \
      failed = 1'b1; \
    end \
  while (0)

  logic [4:0] a[*];

  initial begin
    a[3] = 5'd3;
    a[9'h100] = 5'd16;
    a[1] = 5'd1;
    a[0] = 5'd31;
    // 3, 8'd3 and 32'd3 are the same index.
    a[8'd3] = 5'd4;

    `check(a.num(), 4);
    `check(a[3], 5'd4);
    `check(a[256], 5'd16);
    `check(a[1], 5'd1);
    `check(a[0], 5'd31);
    `check(a[2], 5'bxxxxx);
    `check(a.exists(256), 1);
    `check(a.exists(255), 0);

    a.delete(1);
    `check(a.num(), 3);
    `check(a.exists(1), 0);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
