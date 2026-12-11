// Test that $monitor can watch a part select that reaches outside the
// vector. Locating the part in the parent value used unsigned arithmetic,
// so for rvar[5:4] the offset wrapped around and the value change callback
// read past the end of the parent value.

module test;

reg [4:1] rvar;

initial begin
  rvar = 4'b1000;
  $monitor("rvar[5:4] = %b rvar[1:0] = %b", rvar[5:4], rvar[1:0]);
  #1 rvar = 4'b0111;
  #1;
  if ((rvar[5:4] === 2'bx0) && (rvar[1:0] === 2'b1x)) $display("PASSED");
  else $display("FAILED: rvar[5:4] = %b rvar[1:0] = %b", rvar[5:4], rvar[1:0]);
  $finish(0);
end

endmodule
