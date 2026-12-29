// Check an output argument of an automatic function that is a word of an
// array, where the index is a variable of the automatic caller.
module test;

   reg failed = 1'b0;
   integer sarr[0:3];
   real    rarr[0:3];
   string  strs[0:3];
   integer si;

`define check(got, exp) \
   if ((got) !== (exp)) begin \
      $display("FAILED(%0d): got %0d, expected %0d", `__LINE__, got, exp); \
      failed = 1'b1; \
   end

   function automatic integer put(input integer n, output integer dst);
      integer tmp1, tmp2;
      tmp1 = 77;
      tmp2 = 88;
      dst = n + 1;
      return 0;
   endfunction

   function automatic integer add(input integer n, inout integer dst);
      dst = dst + n;
      return dst;
   endfunction

   function automatic void put2(output integer a, output integer b);
      a = 5;
      b = 6;
   endfunction

   function automatic void put_real(output real dst);
      dst = 1.5;
   endfunction

   function automatic void put_string(output string dst);
      dst = "abc";
   endfunction

   function automatic integer twice(input integer n);
      return 2*n;
   endfunction

   // An array of the automatic caller.
   function automatic integer local_array(input integer first);
      integer items[0:3];
      integer res;
      for (integer i = 0; i < 4; i = i + 1)
	res = put(first + i, items[i]);
      for (integer i = 0; i < 4; i = i + 1)
	res = add(10, items[i]);
      return items[0]*1000000 + items[1]*10000 + items[2]*100 + items[3];
   endfunction

   // Static arrays, more outputs, and a function call in the index.
   function automatic void static_array(input integer a, input integer b);
      put2(sarr[b], sarr[a]);
      put_real(rarr[b]);
      put_string(strs[a+1]);
      void'(put(41, sarr[twice(b)]));
   endfunction

   // A recursive function.
   function automatic integer recurse(input integer n, output integer dst);
      integer items[0:3];
      items[n] = 0;
      if (n > 0) void'(recurse(n-1, items[n]));
      dst = items[n] + 1;
      return dst;
   endfunction

   initial begin
      `check(local_array(0), 11121314)
      `check(local_array(1), 12131415)

      static_array(0, 1);
      `check(sarr[0], 6)
      `check(sarr[1], 5)
      `check(sarr[2], 42)
      if (rarr[1] != 1.5 || strs[1] != "abc") begin
	 $display("FAILED: real or string output");
	 failed = 1'b1;
      end

      // From a static scope.
      si = 3;
      void'(put(6, sarr[si]));
      `check(sarr[3], 7)
      void'(recurse(3, sarr[si]));
      `check(sarr[3], 4)

      if (!failed) $display("PASSED");
   end

endmodule
