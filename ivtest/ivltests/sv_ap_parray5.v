// Check that the values of a packed array assignment pattern are truncated to
// the width of the array elements.

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %h, got %h", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  typedef logic [1:0][7:0] array_t;

  function array_t pair(int val);
    return '{val, val + 1};
  endfunction

  localparam array_t P = pair(300);

  int i = 32'h12345678;
  logic signed [3:0] s = -4'sd2;
  array_t x;
  array_t y[2];
  logic [1:0][1:0][3:0] z;
  wire array_t w;

  assign w = '{i, s};

  initial begin
    x = '{i, i + 1};
    `check(x, 16'h7879)
    x = '{1: i, 0: i + 2};
    `check(x, 16'h787a)
    x = '{default: i};
    `check(x, 16'h7878)
    x = '{2{i}};
    `check(x, 16'h7878)
    x = '{s, 300.7};
    `check(x, 16'hfe2d)
    y = '{'{i, i + 1}, '{i + 2, i + 3}};
    `check(y[0], 16'h7879)
    `check(y[1], 16'h7a7b)
    z = '{'{i, i + 1}, '{i + 2, i + 3}};
    `check(z, 16'h89ab)
    `check(pair(i), 16'h7879)
    `check(P, 16'h2c2d)
    #1;
    `check(w, 16'h78fe)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
