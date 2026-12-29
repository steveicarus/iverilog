// Check the number formats of $display with a constant string.
module test;
   parameter P = "ab";
   reg [15:0] val = "ab";
   reg [8*32-1:0] str, exp;
   reg failed = 1'b0;

   task check(input integer id);
      if (str !== exp) begin
	 $display("FAILED: check %0d: got '%0s', expected '%0s'", id, str, exp);
	 failed = 1'b1;
      end
   endtask

   initial begin
      // The value must be the same as that of a vector.
      $sformat(str, "%o", "ab");    $sformat(exp, "%o", val);    check(1);
      $sformat(str, "%o", P);                                    check(2);
      exp = "060542";                                            check(3);
      $sformat(str, "%o", "a");     exp = "141";                 check(4);
      $sformat(str, "%o", "abc");   exp = "30261143";            check(5);
      $sformat(str, "%o", "abcd");  exp = "14130461544";         check(6);
      $sformat(str, "%f", "ab");    exp = "24930.000000";        check(7);
      $sformat(str, "%f", P);                                    check(8);
      $sformat(str, "%0.1f", "abcde"); exp = "418262508645.0";   check(9);
      $sformat(str, "%g", "a");     exp = "97";                  check(10);
      $sformat(str, "%0.2e", "d");  exp = "1.00e+02";            check(11);

      if (!failed) $display("PASSED");
   end
endmodule
