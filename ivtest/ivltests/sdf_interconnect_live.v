// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module source(input [1:0] d, output [1:0] Q, output S);
   assign Q = d;
   assign S = d[0];
endmodule

module sink(input I, output O);
   assign O = I;
endmodule

module top;
   reg [1:0] d;
   wire [1:0] bus;
   wire scalar, selected, direct, peer;
   source src(d, bus, scalar);
   sink a(bus[1], selected), b(scalar, direct), c(bus[1], peer);

   integer errors;
   task check;
      input [2:0] expected;
      begin
         if ({selected,direct,peer} !== expected) begin
            $display("At %0d ps got %b, expected %b", $time,
                     {selected,direct,peer}, expected);
            errors = errors + 1;
         end
      end
   endtask

   initial begin
      errors = 0;
      d = 2'b01;
      #10 $sdf_annotate("ivltests/sdf_interconnect_live.sdf", top);
      #9 check(3'b010);

      // The selected bit must deliver 0->X at 25 ps. The scalar
      // must use the 1->0 delay (7 ps). X->0 would take 12 ps.
      #1 d = 2'bx0;
      #4 check(3'b01x);
      #2 check(3'bx1x);
      #2 check(3'bx0x);

      #12 d = 2'b11;
      #4 check(3'bx01);
      #2 check(3'b101);
      #2 check(3'b111);
      if (!errors) $display("PASSED");
   end
endmodule
