// SPDX-License-Identifier: GPL-2.0-or-later

module test;
   reg a, b;
   wire [2:0] y;
   integer errors = 0;

   assign (weak1, weak0) y[2] = a;
   assign (pull1, pull0) y[0] = b;

   task check;
      input [87:0] expected;
      reg [87:0] actual;
      begin
         #1;
         $sformat(actual, "%v", y);
         if (actual !== expected) begin
            $display("FAILED, expected %s, got %s", expected, actual);
            errors = errors + 1;
         end
      end
   endtask

   initial begin
      a = 1;
      b = 0;
      check("We1_HiZ_Pu0");
      a = 0;
      b = 1;
      check("We0_HiZ_Pu1");
      if (errors == 0) $display("PASSED");
   end
endmodule
