// GitHub issue #1466: Check the unpacked dimensions of non-ANSI ports. A port
// declaration without a net or variable declaration used to ignore them.

// Only a port declaration.
module port_only(o, i, last);
  parameter N = 2;
  output signed [7:0] o[N-1:0], last;
  input signed [7:0] i[N-1:0];

  genvar idx;
  generate
    for (idx = 0; idx < N; idx = idx + 1) begin : loop
      assign o[idx] = -i[idx];
    end
  endgenerate

  assign last = i[N-1];
endmodule

// The port also has a net or variable declaration. The declarations can be in
// any order, and [3] is the same as [0:2].
module port_and_net(o, i);
  output [7:0] o[3];
  input [7:0] i[0:2];
  reg [7:0] o[0:2];
  wire [7:0] i[0:2];

  always @* begin
    o[0] = i[2];
    o[1] = i[1];
    o[2] = i[0];
  end
endmodule

module net_first(o);
  reg [7:0] o[0:1];
  output [7:0] o[0:1];

  initial begin
    o[0] = 8'd3;
    o[1] = 8'd4;
  end
endmodule

// This is the module of the issue, but with more dimensions.
module multi(a);
  output [1:0][3:0] a[0:1][0:2];
  assign a[0][0] = 8'h12;
  assign a[1][2][1] = 4'h9;
  assign a[1][2][0][3:0] = 4'h5;
endmodule

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %0d, got %0d", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  reg signed [7:0] a[3:0];
  wire signed [7:0] b[3:0];
  wire signed [7:0] last;
  reg [7:0] c[0:2];
  wire [7:0] d[0:2];
  wire [7:0] e[0:1];
  wire [1:0][3:0] f[0:1][0:2];

  port_only #(4) i_port_only (.o(b), .i(a), .last(last));
  port_and_net i_port_and_net (d, c);
  net_first i_net_first (e);
  multi i_multi (f);

  initial begin
    a[0] = 1;
    a[1] = -2;
    a[2] = 3;
    a[3] = -4;
    c[0] = 8'd10;
    c[1] = 8'd11;
    c[2] = 8'd12;
    #1;

    `check(b[0], -1)
    `check(b[1], 2)
    `check(b[2], -3)
    `check(b[3], 4)
    `check(last, -4)

    `check(d[0], 8'd12)
    `check(d[1], 8'd11)
    `check(d[2], 8'd10)

    `check(e[0], 8'd3)
    `check(e[1], 8'd4)

    `check(f[0][0], 8'h12)
    `check(f[0][1], 8'hzz)
    `check(f[1][2], 8'h95)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
