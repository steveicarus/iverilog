// Check that a dimension list whose product overflows is rejected, even
// when each single dimension fits.

module test;
  logic [65535:0][65536:0] v;

  initial begin
    $display("%0d", $bits(v));
    $display("FAILED: this should not compile");
  end
endmodule
