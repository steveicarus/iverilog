// Check a cast to string with the different kinds of vector expressions.
module test;
   typedef struct packed { bit [15:0] a; bit [15:0] b; } st_t;

   class C;
      int prop = 32'h41424344;
      function int get();
	 return prop;
      endfunction
   endclass

   string s;
   int i = 32'h41424344;
   bit [15:0] v = 16'h5859;
   reg [31:0] mem[2];
   int q[$];
   int d[];
   st_t st = 32'h31323334;
   C c = new;
   reg failed = 1'b0;

`define check(expr, exp) \
   s = string'(expr); \
   if (s != exp) begin \
      $display("FAILED(%0d): got '%s', expected '%s'", `__LINE__, s, exp); \
      failed = 1'b1; \
   end

   function automatic int func(int n);
      return n + 1;
   endfunction

   initial begin
      mem[1] = 32'h45464748;
      q.push_back(32'h494a4b4c);
      d = new[2];
      d[1] = 32'h4d4e4f50;

      `check(func(32'h41424343), "ABCD")
      `check(i[15:0], "CD")
      `check(i[8 +: 8], "C")
      `check(st.a, "12")
      `check(st.b, "34")
      `check(q[0], "IJKL")
      `check(d[1], "MNOP")
      `check(c.prop, "ABCD")
      `check(c.get(), "ABCD")
      `check($signed(v), "XY")
      `check($unsigned(i[31:16]), "AB")
      `check(q.pop_front(), "IJKL")

      // These did work already.
      `check(i, "ABCD")
      `check(mem[1], "EFGH")
      `check(st, "1234")
      `check(i + 1, "ABCE")
      `check({v, v}, "XYXY")
      `check("text", "text")
      `check(failed ? 32'h30303030 : i, "ABCD")

      // The string operands do not change.
      s = "hello";
      `check(s.substr(1, 2), "el")

      if (!failed) $display("PASSED");
   end
endmodule
