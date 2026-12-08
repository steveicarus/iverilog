// Check that a local variable with a declaration initializer works in an
// automatic function or task whose body is a single statement (issue #1935).

module test;

  function automatic logic [3:0] f(input logic [3:0] x);
    logic [3:0] tmp = x;
    f = tmp;
  endfunction

  function automatic logic [3:0] g(input logic [3:0] x);
    logic [3:0] tmp = x;
    g = 4'd5;
  endfunction

  function automatic logic [7:0] h(input logic [7:0] x);
    logic [7:0] a = x;
    logic [7:0] b = a + 8'd1;
    h = b;
  endfunction

  function automatic integer fact(input integer n);
    integer m = n;
    fact = (m <= 1) ? 1 : m * fact(m - 1);
  endfunction

  task automatic t(input logic [3:0] x, output logic [3:0] y);
    logic [3:0] tmp = x;
    y = tmp;
  endtask

  logic [3:0] r;
  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d). '%s' expected %0d, got %0d", `__LINE__, \
               `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  initial begin
    `check(f(4'd3), 4'd3)
    `check(g(4'd3), 4'd5)
    `check(h(8'd41), 8'd42)
    `check(fact(5), 120)
    t(4'd9, r);
    `check(r, 4'd9)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
