// Check that a macro argument that exactly fills the preprocessor
// argument buffer does not overrun it when a further argument
// follows. The argument below is two characters short of the buffer
// size, which leaves no room for the nul that ends the empty second
// argument.
`define PAIR(a,b) a b

module test();

reg [7:0] res;

initial begin
  res = `PAIR(8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1+8'd1,);
  if (res === 8'd51)
    $display("PASSED");
  else
    $display("FAILED: res = %0d", res);
end

endmodule
