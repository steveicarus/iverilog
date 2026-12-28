// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ns/1ns

module test;
   reg a;
   wire [3:0] y, observed;
   integer errors = 0;

   assign (weak1, weak0) #1 y[2] = a;
   nmos pass[3:0] (observed, y, 1'b1);
   assign (pull1, pull0) observed[2] = 1'b0;

   task check;
      input expected_y, expected_out;
      begin
         #2;
         if (y !== {1'bz, expected_y, 2'bzz} ||
             observed !== {1'bz, expected_out, 2'bzz}) begin
            $display("FAILED at %0d, y=%b observed=%b", $time, y, observed);
            errors = errors + 1;
         end
      end
   endtask

   initial begin
      a = 1;
      check(1, 0);
      // The logic value stays high. Only its drive strength changes.
      force y[2] = 1'b1;
      check(1, 1);
      // Restoring the weak one must leave the pull-down in control.
      release y[2];
      check(1, 0);
      a = 0;
      check(0, 0);
      force y[2] = 1'b0;
      a = 1;
      check(0, 0);
      release y[2];
      check(1, 0);
      if (errors == 0) $display("PASSED");
   end
endmodule
