// Check nonblocking assignments to an l-value concatenation of a variable and
// an element of a fixed-size unpacked array.

module test;

  bit failed = 1'b0;
  logic [7:0] x, y;
  logic [7:0] u[4];
  integer i;

  `define check(val, exp) \
    if (val !== exp) begin \
      $display("FAILED(%0d). '%s' expected %h, got %h", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end

  initial begin
    x = 8'h00;
    u[1] = 8'h00;
    {x, u[1]} <= 16'h1234;
    `check(x, 8'h00);
    `check(u[1], 8'h00);
    #1;
    `check(x, 8'h12);
    `check(u[1], 8'h34);

    u[3] = 8'ha5;
    i = 2;
    {u[i], x} <= 16'h5678;
    i = 3;
    #1;
    `check(u[2], 8'h56);
    `check(u[3], 8'ha5);
    `check(x, 8'h78);

    u[0] = 8'h11;
    y = 8'h22;
    {x, {u[0], y}} <= #2 24'h9abcde;
    #1;
    `check(x, 8'h78);
    `check(u[0], 8'h11);
    `check(y, 8'h22);
    #2;
    `check(x, 8'h9a);
    `check(u[0], 8'hbc);
    `check(y, 8'hde);
    `check(u[1], 8'h34);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
