// Check that a procedural write to a slice of a multi-dimensional packed
// array with a constant out of range or undefined index does nothing and
// does not abort the compiler (issue #1936).

module test;

  logic [1:0][2:0] r;
  logic [5:4][3:0] h;
  logic [0:1][3:0] a;
  logic [1:0][1:0][1:0] c;
  logic [1:0][2:0] m [0:1];
  logic [1:0][2:0] q, s;
  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d). '%s' expected %b, got %b", `__LINE__, \
               `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  always_comb begin
    s = 6'b010101;
    s[2] = 3'b111;
    s[1] = 3'b000;
  end

  initial begin
    r = '0;
    r[2] = 3'b111;
    r[-1] = 3'b111;
    `check(r, 6'b000000)
    r[1] = 3'b101;
    `check(r, 6'b101000)

    h = '0;
    h[3] = 4'hf;
    h[6] = 4'hf;
    h[1'bx] = 4'hf;
    `check(h, 8'h00)
    h[5] = 4'ha;
    `check(h, 8'ha0)

    a = '0;
    a[2] = 4'hf;
    a[0] = 4'h5;
    `check(a, 8'h50)

    c = '0;
    c[0][2] = 2'b11;
    c[2][0] = 2'b11;
    c[1][1] = 2'b10;
    `check(c, 8'b10000000)

    m[0] = '0;
    m[0][3] = 3'b111;
    `check(m[0], 6'b000000)

    q = '0;
    q[2] <= 3'b111;
    q[0] <= 3'b011;
    #1;
    `check(q, 6'b000011)
    `check(s, 6'b000101)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
