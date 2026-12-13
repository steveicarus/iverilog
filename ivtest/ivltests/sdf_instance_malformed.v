`timescale 1ps/1ps
module buffer_cell(input A, C, output Y);
  reg notifier;
  initial notifier = 0;
  buf (Y, A);
  specify
    (A => Y) = (2, 3);
    $width(posedge C, 2, 0, notifier);
  endspecify
endmodule

module tb;
  reg a, clk;
  wire y;
  buffer_cell dut(a, clk, y);

  // Keep the earlier rise delay and apply the later fall delay.
  always @(y) if ($time >= 20) $display("Y %b at %0d", y, $time);
  always @(posedge clk) $display("Sampled %b at %0d", y, $time);

  initial begin
    $sdf_annotate("ivltests/sdf_instance_malformed.sdf", dut);
    a = 0;
    clk = 0;
    #20 a = 1;
    #5 clk = 1;
    #5 clk = 0; // Meets the original width of 2 ps but would violate 9 ps.
    #10 a = 0;
    #20 $display("Notifier %b", dut.notifier);
    $finish(0);
  end
endmodule
