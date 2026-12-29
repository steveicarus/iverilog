// Check that a real value needs at least one digit before or after the
// decimal point.
module test;
   real val;
   integer res;
   reg [7:0] ch;
   reg failed = 1'b0;

   task check(input integer id, input integer exp, input real eval);
      begin
      if (res !== exp || val != eval) begin
	 $display("FAILED: check %0d: got %0d %f, expected %0d %f", id, res,
	          val, exp, eval);
	 failed = 1'b1;
      end
      val = 9.0;
      end
   endtask

   initial begin
      val = 9.0;
      res = $sscanf(".", "%f", val);      check(1, 0, 9.0);
      res = $sscanf("-.", "%f", val);     check(2, 0, 9.0);
      res = $sscanf("+.x", "%f", val);    check(3, 0, 9.0);
      res = $sscanf(".e5", "%e", val);    check(4, 0, 9.0);
      res = $sscanf(". 5", "%g", val);    check(5, 0, 9.0);
      res = $sscanf("-", "%f", val);      check(6, 0, 9.0);
      res = $sscanf("abc", "%f", val);    check(7, 0, 9.0);

      res = $sscanf("5.", "%f", val);     check(10, 1, 5.0);
      res = $sscanf(".5", "%f", val);     check(11, 1, 0.5);
      res = $sscanf("-.5", "%f", val);    check(12, 1, -0.5);
      res = $sscanf("+2.5e1", "%f", val); check(13, 1, 25.0);
      res = $sscanf("5.e1", "%f", val);   check(14, 1, 50.0);
      res = $sscanf(".5x", "%f%c", val, ch); check(15, 2, 0.5);
      res = $sscanf("7", "%f", val);      check(16, 1, 7.0);

      if (!failed) $display("PASSED");
   end
endmodule
