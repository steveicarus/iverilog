// SPDX-License-Identifier: GPL-2.0-or-later

module driver(input a, output [1:0] y);
   assign (weak1, weak0) y[1] = a;
endmodule

module tb;
   reg a, other;
   wire [1:0] y;
   driver dut(a, y);
   assign (pull1, pull0) y[1] = other;
   integer errors = 0;

   task check;
      input [1:0] expected;
      begin
         #1;
         if (y !== expected) begin
            $display("FAILED at %0d, y=%b expected %b", $time, y, expected);
            errors = errors + 1;
         end
      end
   endtask

   initial begin
      // The pull driver wins in both directions.
      a = 1;
      other = 0;
      check(2'b0z);
      a = 0;
      other = 1;
      check(2'b1z);
      other = 1'bz;
      check(2'b0z);
      if (errors == 0) $display("PASSED");
   end
endmodule
