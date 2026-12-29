// SPDX-License-Identifier: GPL-2.0-or-later
// A reused assignment operand must not see the other driver of its load.
module test;
   wire src;
   wire a, b, c, u;
   reg d;
   integer errors = 0;

   assign src = 1'b1;
   assign a = {src};
   assign b = src;
   assign c = {{0{1'b0}},src};
   assign u = $unsigned(src);
   assign u = d;
   assign a = d;
   assign b = d;
   assign c = d;

   task check;
      input expected;
      begin
         #1;
         if ({src,a,b,c,u} !== {1'b1,{4{expected}}}) begin
            $display("FAILED, src=%b a=%b b=%b c=%b u=%b", src,a,b,c,u);
            errors = errors + 1;
         end
      end
   endtask

   initial begin
      d = 1'bz;
      check(1);
      d = 0;
      check(1'bx);
      d = 1'bz;
      check(1);
      if (errors == 0) $display("PASSED");
   end
endmodule
