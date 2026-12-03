`timescale 1ps/1ps
module cell_ff(input clk, d, neighbor, output [2:1] lane,
               output scalar_d, output reg bit_q, scalar_q);
  assign lane[1] = neighbor;
  always @(posedge clk) begin
    bit_q <= lane[2];
    scalar_q <= scalar_d;
  end
  specify
    $setuphold(posedge clk, posedge d, 116, -62,,,,,lane[2]);
    $setuphold(posedge clk, negedge d, 116, -62,,,,,scalar_d);
  endspecify
endmodule

module tb;
  reg clk, d, neighbor;
  wire [2:1] lane;
  wire scalar_d, bit_q, scalar_q;
  cell_ff dut(clk,d,neighbor,lane,scalar_d,bit_q,scalar_q);
  integer bit_rises, scalar_rises;
  reg failed;
  always @(posedge lane[2]) if ($time > 100) begin
    bit_rises = bit_rises + 1;
    if ($time != 263) begin
      $display("FAILED selected data at %0d", $time);
      failed = 1;
    end
  end
  always @(posedge scalar_d) if ($time > 100) begin
    scalar_rises = scalar_rises + 1;
    if ($time != 263) begin
      $display("FAILED scalar data at %0d", $time);
      failed = 1;
    end
  end
  initial begin
    failed=0; bit_rises=0; scalar_rises=0; clk=0; d=0; neighbor=0;
    // At 220 ps both flops must still see the old bit; D arrives at 263 ps.
    #200 d=1;
    #10 neighbor=1;
    #10 clk=1;
    #1 if ({bit_q,scalar_q,lane} !== 4'b0001) begin
      $display("FAILED first sample");
      failed = 1;
    end
    #59 clk=0;
    #120 clk=1;
    #1 if ({bit_q,scalar_q,lane} !== 4'b1111 || bit_rises!=1 || scalar_rises!=1)
      $display("FAILED second sample or delivery count");
    else if (!failed) $display("PASSED");
    $finish(0);
  end
endmodule
