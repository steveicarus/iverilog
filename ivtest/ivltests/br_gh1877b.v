// GitHub issue #1877: Dynamic and associative arrays of packed structs. The
// members of an element can be read and written.

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %h, got %h", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  typedef struct packed {
    logic [7:0] a;
    logic signed [7:0] s;
  } elem_t;

  typedef struct packed {
    bit [7:0] a;
    bit [7:0] b;
  } bit_t;

  elem_t d[];
  elem_t copy[];
  elem_t e;
  bit_t b[];
  elem_t name[string];
  bit_t num[int];
  string kx = "x";
  string ky = "y";

  initial begin
    d = new[3];
    `check(d[0].a, 8'hxx)
    d[0] = '{8'h12, -8'sd2};
    d[1].a = 8'h34;
    `check(d[0].a, 8'h12)
    `check(d[0].s + 0, -2)
    `check(d[1], 16'h34xx)
    d[1].s = 8'sd5;
    d[1].s -= 8'sd6;
    `check(d[1], 16'h34ff)
    e = d[1];
    `check(e.a, 8'h34)
    copy = new[4](d);
    `check(copy[1].a, 8'h34)
    copy = '{'{8'd1, 8'd2}, '{8'd3, 8'd4}};
    `check(copy.size(), 2)
    `check(copy[1].s, 8'sd4)
    copy[1].a[7:4] = 4'hf;
    `check(copy[1], 16'hf304)

    b = new[2];
    `check(b[1].a, 8'h00)
    b[1].b = 8'h56;
    `check(b[1], 16'h0056)

    name[kx] = '{8'h11, 8'h22};
    name[ky].a = 8'h33;
    `check(name[kx].s, 8'h22)
    `check(name[ky], 16'h33xx)
    `check(name.num(), 2)
    num[-4].a = 8'h44;
    num[-4].b++;
    `check(num[-4], 16'h4401)
    `check(num.size(), 1)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
