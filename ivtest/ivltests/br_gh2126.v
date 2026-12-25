// Check that $signed() and $unsigned() of an argument that fails to elaborate
// give a compile error instead of a compiler crash (GitHub issue #2126).

module test;
  reg [7:0] a;
  reg [7:0] b;
  wire [7:0] c;

  assign c = $signed(a[nope1]) + 8'd1;

  initial begin
    b = $unsigned(a[nope2]);
    if ($signed(a[nope3 +: 4]) > 0) b = 8'd1;
    $display("FAILED: this should not compile");
  end
endmodule
