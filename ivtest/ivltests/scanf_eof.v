// Check that $fscanf and $sscanf return EOF when the input ends before
// anything is matched, also if there is still white space to skip.
module test;
   integer fd, res, val;
   reg [7:0] ch;
   reg [63:0] str;
   real rval;
   reg failed = 1'b0;

   task check(input integer id, input integer exp);
      if (res !== exp) begin
	 $display("FAILED: check %0d: got %0d, expected %0d", id, res, exp);
	 failed = 1'b1;
      end
   endtask

   initial begin
      fd = $fopen("work/scanf_eof.txt", "w");
      $fwrite(fd, "12\n34 \n\n");
      $fclose(fd);

      fd = $fopen("work/scanf_eof.txt", "r");
      res = $fscanf(fd, "%d", val); check(1, 1);
      res = $fscanf(fd, "%d", val); check(2, 1);
      res = $fscanf(fd, "%d", val); check(3, -1);
      res = $fscanf(fd, "%d", val); check(4, -1);
      if (val !== 34) begin
	 $display("FAILED: val is %0d", val);
	 failed = 1'b1;
      end
      $fclose(fd);

      // Every code that skips white space.
      res = $sscanf(" ", "%b", val); check(10, -1);
      res = $sscanf(" ", "%o", val); check(11, -1);
      res = $sscanf(" ", "%d", val); check(12, -1);
      res = $sscanf(" ", "%h", val); check(13, -1);
      res = $sscanf(" ", "%x", val); check(14, -1);
      res = $sscanf(" ", "%s", str); check(15, -1);
      res = $sscanf(" ", "%f", rval); check(16, -1);
      res = $sscanf(" ", "%e", rval); check(17, -1);
      res = $sscanf(" ", "%g", rval); check(18, -1);
      res = $sscanf(" ", "%t", rval); check(19, -1);
      res = $sscanf(" ", " %d", val); check(20, -1);
      res = $sscanf(" ", "%*d", val); check(21, -1);

      // White space is a character for %c.
      res = $sscanf(" ", "%c", ch); check(30, 1);
      res = $sscanf(" ", " %c", ch); check(31, -1);

      // The input ends in the text of the format.
      res = $sscanf("ab", "abc%d", val); check(40, -1);
      res = $sscanf("ab", "ab%d", val); check(41, -1);

      // A match fail is not the end of the input.
      res = $sscanf("ab", "ax%d", val); check(50, 0);
      res = $sscanf(" q", "%h", val); check(51, 0);
      res = $sscanf(" -", "%d", val); check(52, 0);

      // The input ends after a match.
      res = $sscanf("5 ", "%d %d", val, val); check(60, 1);
      res = $sscanf("5 ", "%d%s", val, str); check(61, 1);
      res = $sscanf("5 ", "%d x", val); check(62, 1);

      // An empty input.
      res = $sscanf("", "%d", val); check(70, -1);

      if (!failed) $display("PASSED");
   end
endmodule
