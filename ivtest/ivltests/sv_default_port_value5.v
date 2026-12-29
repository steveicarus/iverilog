// Check that real and unpacked array input ports of a root module use their
// default values.

module test(
  input real r = 1.5,
  input logic [3:0] a [1:0] = '{4'd1, 4'd2}
);

initial begin
  #1;
  if (r == 1.5 && a[1] === 4'd1 && a[0] === 4'd2)
    $display("PASSED");
  else
    $display("FAILED");
end

endmodule
