// Check the relational operators with a string variable and a literal. The
// result depends on the value of the string, so it can not be known when
// the design is compiled.
module test;

   string s;
   string q[$];
   string a[2];
   int    count = 0;
   reg    failed = 1'b0;

   class C;
      string name;
   endclass
   C c;

`define check(expr, val) \
   count = count + 1; \
   if ((expr) !== (val)) begin \
      $display("FAILED: check %0d: got %b, expected %b", count, (expr), (val)); \
      failed = 1'b1; \
   end

   initial begin
      s = "g";
      `check(s <  "f", 1'b0)
      `check(s <= "f", 1'b0)
      `check(s >  "f", 1'b1)
      `check(s >= "f", 1'b1)
      `check(s <  "h", 1'b1)
      `check(s <= "h", 1'b1)
      `check(s >  "h", 1'b0)
      `check(s >= "h", 1'b0)
      `check(s <  "g", 1'b0)
      `check(s <= "g", 1'b1)
      `check(s >  "g", 1'b0)
      `check(s >= "g", 1'b1)

      // The literal on the left side.
      `check("f" <  s, 1'b1)
      `check("f" <= s, 1'b1)
      `check("f" >  s, 1'b0)
      `check("f" >= s, 1'b0)
      `check("h" <  s, 1'b0)
      `check("h" >  s, 1'b1)
      `check("g" >= s, 1'b1)
      `check("g" >  s, 1'b0)

      // Different lengths. The comparison is lexicographic.
      `check(s <  "abc", 1'b0)
      `check(s <= "abc", 1'b0)
      `check(s <  "ga",  1'b1)
      s = "abc";
      `check(s <  "b",  1'b1)
      `check(s <  "ab", 1'b0)
      `check(s >  "ab", 1'b1)

      // An empty string.
      s = "";
      `check(s <  "a", 1'b1)
      `check(s >  "a", 1'b0)
      `check("a" > s,  1'b1)

      // The other places that a string can come from.
      q.push_back("g");
      `check(q[0] <  "f", 1'b0)
      `check("f" >= q[0], 1'b0)
      a[1] = "g";
      `check(a[1] <= "f", 1'b0)
      c = new;
      c.name = "g";
      `check(c.name < "f", 1'b0)

      // The same as a condition.
      s = "g";
      if (s < "f") begin
	 $display("FAILED: if (s < \"f\")");
	 failed = 1'b1;
      end

      if (!failed) $display("PASSED");
   end

endmodule
