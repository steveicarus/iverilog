// Check that a packed dimension whose total size does not fit in the
// width type gives a compile error instead of silently wrapping to zero.
// With an unsigned W of 0, [W-1:0] is [4294967295:0] (2**32 bits).

module test;
  localparam int unsigned W = 0;

  logic [W-1:0] v;
  logic [4294967295:0] w;

  initial begin
    $display("%0d %0d", $bits(v), $bits(w));
    $display("FAILED: this should not compile");
  end
endmodule
