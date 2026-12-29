// An unpacked array item of a concatenation with a different element type
// is not supported.

module top;
  int q[$];
  byte b[$];

  initial begin
    q = {b, 1};
    $display("FAILED");
  end
endmodule
