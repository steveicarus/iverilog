// An iff qualifier in the event control of a non-blocking assignment is
// not currently supported.

module test;

  reg clk = 1'b0;
  reg en = 1'b0;
  reg [7:0] d = 8'd9;
  reg [7:0] q = 8'd0;

  initial q <= @(posedge clk iff en) d;

  initial $display("FAILED");

endmodule
