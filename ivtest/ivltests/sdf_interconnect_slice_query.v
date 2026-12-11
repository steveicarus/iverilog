// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module source(input [1:0] d, output [3:0] Q); assign Q = {2'b00,d}; endmodule
module sink(input [1:0] I, output [1:0] q); assign q = I; endmodule
module top;
   reg [1:0] d;
   wire [3:0] bus;
   wire [1:0] target, bypass;
   source src(d,bus);
   sink left(bus[1:0],target), peer(bus[1:0],bypass);
   initial begin
      d=0; #20 d=3; #20 d=0; #20 d=3; #20 d=0; #20 d=3; #15 $finish;
   end
endmodule
