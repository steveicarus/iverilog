// Check that the input ports of a root module use their default values.

module test #(
  parameter P = 5
) (
  input wire a = 1'b1,
  input wire [7:0] b = 8'd10,
  input wire [3:0] c = P + 1,
  input var logic [3:0] d = 4'd3,
  input bit [3:0] e = 4'b1x0z,
  input wire signed [7:0] f = -2,
  input wire [3:0] g = 8'ha5,
  input wire n,
  output wire [7:0] o
);

reg failed = 1'b0;

`define check(val, exp) \
  if (val !== exp) begin \
    $display("FAILED(%0d). '%s' expected %b, got %b", `__LINE__, \
             `"val`", exp, val); \
    failed = 1'b1; \
  end

assign o = b + 8'd1;

initial begin
  #1;
  `check(a, 1'b1)
  `check(b, 8'd10)
  `check(c, 4'd6)
  `check(d, 4'd3)
  `check(e, 4'b1000)
  `check(f, -8'sd2)
  `check(g, 4'h5)
  `check(n, 1'bz)
  `check(o, 8'd11)

  if (!failed)
    $display("PASSED");
end

endmodule
