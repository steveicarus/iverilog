// Check that digits can be separated by an underscore.
module test;
   reg [15:0] val;
   integer res;
   reg failed = 1'b0;

   task check(input integer id, input [15:0] exp);
      if (res !== 1 || val !== exp) begin
	 $display("FAILED: check %0d: got %0d %b, expected 1 %b", id, res,
	          val, exp);
	 failed = 1'b1;
      end
   endtask

   initial begin
      res = $sscanf("1_0", "%b", val);       check(1, 16'b10);
      res = $sscanf("1__0", "%b", val);      check(2, 16'b10);
      res = $sscanf("10_", "%b", val);       check(3, 16'b10);
      res = $sscanf("1_", "%b", val);        check(4, 16'b1);
      res = $sscanf("1010_1x0z", "%b", val); check(5, 16'b1010_1x0z);
      res = $sscanf("x_1", "%b", val);       check(6, 16'bx1);
      res = $sscanf("1_7", "%o", val);       check(7, 16'o17);
      res = $sscanf("7_", "%o", val);        check(8, 16'o7);
      res = $sscanf("1_f", "%h", val);       check(9, 16'h1f);
      res = $sscanf("f_", "%h", val);        check(10, 16'hf);
      res = $sscanf("1_9", "%d", val);       check(11, 16'd19);

      if (!failed) $display("PASSED");
   end
endmodule
