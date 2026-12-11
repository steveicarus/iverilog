module test;
  reg [64:0] base;
  reg signed [3:0] exponent;
  wire [64:0] net_result = base ** exponent;
  reg passed = 1;

  task check;
    input [64:0] value, expected;
    reg [64:0] result;
    begin
      base = value;
      #1;
      result = base ** exponent;
      if (result !== expected || net_result !== expected) begin
        $display("FAILED: %h ** %d: expected %h, got %h (proc), %h (net)",
                 value, exponent, expected, result, net_result);
        passed = 0;
      end
    end
  endtask

  initial begin
    exponent = -1;
    check(0, 65'bx);
    check(1, 1);
    check(65'h1_0000_0000_0000_0000, 0);
    check(65'h1_0000_0000_0000_0001, 0);
    check({65{1'b1}}, 0);
    exponent = -2;
    check(1, 1);
    if (passed) $display("PASSED");
  end
endmodule
