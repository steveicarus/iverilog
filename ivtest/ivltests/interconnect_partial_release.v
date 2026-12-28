// SPDX-License-Identifier: GPL-2.0-or-later

module receiver(input [3:0] d, output [3:0] y);
   assign y = d;
endmodule

module tb;
   reg [3:0] a;
   wire [3:0] d, y;
   assign d = a;
   receiver dut(d, y);
   integer errors = 0;

   task check;
      input [3:0] expected;
      begin
         #1;
         if (y !== expected) begin
            $display("FAILED at %0d, y=%b expected %b", $time, y, expected);
            errors = errors + 1;
         end
      end
   endtask

   initial begin
      a = 4'b1010;
      check(4'b1010);
      force d[2] = 1'b1;
      check(4'b1110);
      a = 4'b0011;
      check(4'b0111);
      // The release updates just bit 2. Keep the other input bits.
      release d[2];
      check(4'b0011);
      if (errors == 0) $display("PASSED");
   end
endmodule
