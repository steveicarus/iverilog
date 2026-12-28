// SPDX-License-Identifier: GPL-2.0-or-later
module sink(input a, b, output y);
   nand (y, a, b);
   specify
      (a => y) = 1;
   endspecify
endmodule

module source(input a, output tap, y, held);
   buf (tap, a);
   sink u(tap, tap, y);
   assign held = 1'b1;
   specify
      (a => tap) = 2;
   endspecify
endmodule

module tb;
   reg a;
   wire tap, y, held;
   source dut(a, tap, y, held);

   integer errors;
   task check;
      input [2:0] expected;
      begin
         if ({tap, y, held} !== expected) begin
            $display("Got %b, expected %b", {tap, y, held}, expected);
            errors = errors + 1;
         end
      end
   endtask

   initial begin
      errors = 0;
      a = 0;
      #5 check(3'b011);
      a = 1;
      #5 check(3'b101);
      if (!errors) $display("PASSED");
   end
endmodule
