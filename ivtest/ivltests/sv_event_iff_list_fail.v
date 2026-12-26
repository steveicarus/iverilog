// An iff qualifier in a list of events is not currently supported.

module test;

  reg clk = 1'b0;
  reg rst_n = 1'b1;
  reg en = 1'b0;
  reg q = 1'b0;

  always @(posedge clk iff en or negedge rst_n)
    q <= ~q;

  initial $display("FAILED");

endmodule
