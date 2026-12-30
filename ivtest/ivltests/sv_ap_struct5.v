// Check that the values of a packed struct assignment pattern are truncated to
// the width of the struct members.

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %h, got %h", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  typedef struct packed {
    logic [3:0] a;
    bit [7:0] b;
    logic signed [11:0] c;
  } struct_t;

  typedef struct packed {
    struct_t s;
    logic [1:0][3:0] v;
  } nested_t;

  function struct_t triple(int val);
    return '{val, val + 1, val + 2};
  endfunction

  localparam struct_t P = triple(5000);

  int i = 32'h12345678;
  logic signed [3:0] s = -4'sd2;
  logic [15:0] u;
  struct_t x;
  nested_t y;
  wire struct_t w;

  assign w = '{i, i, s};

  initial begin
    x = '{i, i + 1, i + 2};
    `check(x, 24'h87967a)
    x = '{a: i, c: i + 1, b: i + 2};
    `check(x, 24'h87a679)
    x = '{default: i};
    `check(x, 24'h878678)
    x = struct_t'{i, i + 1, i + 2};
    `check(x, 24'h87967a)
    x = '{u, u, u};
    `check(x, 24'hx00xxx)
    y = '{'{i, i + 1, i + 2}, '{i + 3, i + 4}};
    `check(y, 32'h87967abc)
    `check(triple(i), 24'h87967a)
    `check(P, 24'h88938a)
    #1;
    `check(w, 24'h878ffe)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
