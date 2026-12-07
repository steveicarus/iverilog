// A single clock feeds two independently timed output bits.
`timescale 1ps/1ps
module clocked(input CLK, input read_en, input [1:0] D, output [1:0] Q);
  reg [1:0] stored;
  always @(posedge CLK) if (read_en) stored <= D;
  assign Q = stored;
  specify
    if (read_en) (posedge CLK => (Q[0] : 1'bx)) = (3,5);
    if (read_en) (posedge CLK => (Q[1] : 1'bx)) = (7,11);
  endspecify
endmodule
module top;
  reg clk, read_en; reg [1:0] data; wire [1:0] q;
  clocked u(clk,read_en,data,q);
  integer count0, count1, errors;
  always @(q[0]) if ($time >= 100) begin
    count0=count0+1;
    if (!(($time == 103 && q[0] === 1'b1) || ($time == 205 && q[0] === 1'b0))) begin
      $display("FAILED: Q[0]=%b at %0d", q[0], $time);
      errors = errors + 1;
    end
  end
  always @(q[1]) if ($time >= 100) begin
    count1=count1+1;
    if (!(($time == 131 && q[1] === 1'b1) || ($time == 237 && q[1] === 1'b0))) begin
      $display("FAILED: Q[1]=%b at %0d", q[1], $time);
      errors = errors + 1;
    end
  end
  initial begin
    clk=0;read_en=1;data=0;count0=0;count1=0;errors=0;
    $sdf_annotate("ivltests/modpath_clocked_output_bits.sdf",u);
    #20 clk=1; #40 clk=0; data=3; #40 clk=1;
    #40 clk=0; data=0; read_en=0; #10 clk=1; #20 clk=0;
    read_en=1; #30 clk=1; #50;
    if (q !== 0 || count0 != 2 || count1 != 2) begin
      $display("FAILED: final Q=%b, Q[0] and Q[1] event counts %0d and %0d", q, count0, count1);
      errors = errors + 1;
    end
    if (errors == 0) $display("PASSED");
    $finish(0);
  end
endmodule
