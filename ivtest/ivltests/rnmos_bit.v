// Only the direct input of the switch retains the vector's strength.
// The assignment to copy supplies a new strong drive.
module test;
  wire [1:0] src;
  wire copy, a, b;
  reg boost;
  reg [1:0] weak_value, strong_value;

  assign (weak0, weak1) src = 2'b10;
  assign src[1] = boost ? 1'b1 : 1'bz;
  assign copy = src[1];
  rnmos (a, src[1], 1'b1);
  rnmos (b, copy, 1'b1);
  assign (weak0, weak1) a = 1'b0;
  assign (weak0, weak1) b = 1'b0;

  initial begin
    boost = 0;
    #1 weak_value = {a, b};
    boost = 1;
    #1 strong_value = {a, b};
    boost = 0;
    #1 if (weak_value !== 2'b01 || strong_value !== 2'b11 || {a, b} !== 2'b01)
      $display("FAILED: %b %b %b", weak_value, strong_value, {a, b});
    else
      $display("PASSED");
  end
endmodule
