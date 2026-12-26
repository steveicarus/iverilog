// A cast or a one-element concatenation can reuse the input net.
// A delay on one assignment must not affect the other loads of that net.
`timescale 1ns/1ps
module test;
  reg [7:0] a;
  wire [8:0] fan;
  wire [7:0] copied, cast;

  assign fan = {1'b0, a};
  assign #1 copied = {1{a}};
  assign #2 cast = $signed(a);

  task check;
    input [7:0] expected_copy, expected_cast;
    begin
      if (fan !== 9'h022 || copied !== expected_copy || cast !== expected_cast) begin
        $display("FAILED at %0t: fan=%h copied=%h cast=%h",
                 $realtime, fan, copied, cast);
        $finish;
      end
    end
  endtask

  initial begin
    a = 8'h11;
    #10 a = 8'h22;
    #0.5 check(8'h11, 8'h11);
    #1   check(8'h22, 8'h11);
    #1   check(8'h22, 8'h22);
    $display("PASSED");
  end
endmodule
