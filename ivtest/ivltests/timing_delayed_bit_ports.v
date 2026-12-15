// Copyright (c) 2026 Stephen Williams (steve@icarus.com)
// SPDX-License-Identifier: GPL-2.0-or-later
// Constant bit-select delayed terminals of $setuphold and $recrem must drive
// only their own bit, also when specify timing is disabled. The scalar
// sources must not be connected to each other through the delayed vector.
`timescale 1ns/1ps

module src_logic(input logic [1:0] a, b, r, output logic A1, A0, B1, B0, R1, R0);
  assign {A1, A0} = a;
  assign {B1, B0} = b;
  assign {R1, R0} = r;
endmodule

module src_wire(input [1:0] a, b, r, output wire A1, A0, B1, B0, R1, R0);
  assign {A1, A0} = a;
  assign {B1, B0} = b;
  assign {R1, R0} = r;
endmodule

module delayed_cell(input CLK, A1, A0, B1, B0, R1, R0);
  wire dC;
  wire [1:0] dA, dB;
  wire [2:1] dR;
  reg n;
  specify
    $setuphold(posedge CLK, posedge A0, 1, 1, n,,, dC, dA[0]);
    $setuphold(posedge CLK, negedge A0, 1, 1, n,,, dC, dA[0]);
    $setuphold(posedge CLK, posedge A1, 1, 1, n,,, dC, dA[1]);
    $setuphold(posedge CLK, negedge A1, 1, 1, n,,, dC, dA[1]);
    $recrem(posedge CLK, B0, 1, 1, n,,, dC, dB[0]);
    $recrem(posedge CLK, B1, 1, 1, n,,, dC, dB[1]);
    $recrem(negedge R0, posedge CLK, 1, 1, n,,, dR[1], dC);
    $recrem(negedge R1, posedge CLK, 1, 1, n,,, dR[2], dC);
  endspecify
endmodule

module tb;
  reg clk;
  logic [1:0] a, b, r;
  wire la1, la0, lb1, lb0, lr1, lr0;
  wire wa1, wa0, wb1, wb0, wr1, wr0;
  reg failed;

  src_logic s_logic(a, b, r, la1, la0, lb1, lb0, lr1, lr0);
  delayed_cell u_logic(clk, la1, la0, lb1, lb0, lr1, lr0);
  src_wire s_wire(a, b, r, wa1, wa0, wb1, wb0, wr1, wr0);
  delayed_cell u_wire(clk, wa1, wa0, wb1, wb0, wr1, wr0);

  task check(input [1:0] ea, eb, er);
    begin
      if ({la1, la0} !== ea || {lb1, lb0} !== eb || {lr1, lr0} !== er) begin
        $display("FAILED logic sources a=%b%b b=%b%b r=%b%b at %0t",
                 la1, la0, lb1, lb0, lr1, lr0, $time);
        failed = 1;
      end
      if (u_logic.dA !== ea || u_logic.dB !== eb || u_logic.dR !== er
          || u_logic.dC !== clk) begin
        $display("FAILED logic delayed dA=%b dB=%b dR=%b dC=%b at %0t",
                 u_logic.dA, u_logic.dB, u_logic.dR, u_logic.dC, $time);
        failed = 1;
      end
      if ({wa1, wa0} !== ea || {wb1, wb0} !== eb || {wr1, wr0} !== er) begin
        $display("FAILED wire sources a=%b%b b=%b%b r=%b%b at %0t",
                 wa1, wa0, wb1, wb0, wr1, wr0, $time);
        failed = 1;
      end
      if (u_wire.dA !== ea || u_wire.dB !== eb || u_wire.dR !== er
          || u_wire.dC !== clk) begin
        $display("FAILED wire delayed dA=%b dB=%b dR=%b dC=%b at %0t",
                 u_wire.dA, u_wire.dB, u_wire.dR, u_wire.dC, $time);
        failed = 1;
      end
    end
  endtask

  initial begin
    failed = 0;
    clk = 0; a = 2'b10; b = 2'b01; r = 2'b11;
    #10 check(2'b10, 2'b01, 2'b11);
    a = 2'b01; b = 2'b10; r = 2'b10;
    #10 check(2'b01, 2'b10, 2'b10);
    clk = 1;
    #10 check(2'b01, 2'b10, 2'b10);
    clk = 0; a = 2'b11; b = 2'b00; r = 2'b01;
    #10 check(2'b11, 2'b00, 2'b01);
    a = 2'b00; b = 2'b11; r = 2'b00;
    #10 check(2'b00, 2'b11, 2'b00);
    if (!failed) $display("PASSED");
    $finish(0);
  end
endmodule
