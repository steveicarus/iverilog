// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module source(input a, output y);
   assign y = a;
endmodule

module sink(input b, output z);
   assign z = b;
endmodule

module interconnect_cell(input a, output y, output z, output w);
   source src(a, y);
   sink peer(y, z);
   sink masked(y, w);
endmodule

module top;
   reg drive;
   wire result, other, third;
   integer errors;
   interconnect_cell dut(drive, result, other, third);

   task check;
      input [2:0] expected;
      begin
         if ({result, other, third} !== expected) begin
            $display("FAILED at %0d ps: got %b, expected %b", $time,
                     {result, other, third}, expected);
            errors = errors + 1;
         end
      end
   endtask

   initial begin
      errors = 0;
      drive = 1;
      // Both inputs are driven high when annotated. Only one reads X.
      #8 force dut.masked.b = 1'bx;
      #2 $sdf_annotate("ivltests/sdf_interconnect_output_fanout.sdf", dut);
      #1 check(3'b11x);
      #1 release dut.masked.b;
      #1 check(3'b111);

      // Both inputs must deliver the first transition to X.
      #7 drive = 1'bx;
      #3 check(3'b111);
      #2 check(3'b1x1);
      #2 check(3'b1xx);
      #2 check(3'bxxx);
      if (!errors) $display("PASSED");
   end
endmodule
