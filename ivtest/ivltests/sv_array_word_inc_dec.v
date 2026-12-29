// Check the increment and decrement operators in an expression when the
// operand is an element of an array.
module test;
   int       a[4];
   reg [3:0] v[2:1];
   real      r[2];
   int       m[2][3];
   int       i, y, calls;
   reg [3:0] n;
   real      x;
   reg       failed = 1'b0;

`define check(got, exp) \
   if ((got) !== (exp)) begin \
      $display("FAILED(%0d): got %0d, expected %0d", `__LINE__, got, exp); \
      failed = 1'b1; \
   end
`define rcheck(got, exp) \
   if ((got) != (exp)) begin \
      $display("FAILED(%0d): got %f, expected %f", `__LINE__, got, exp); \
      failed = 1'b1; \
   end

   function int next(int n);
      calls = calls + 1;
      return n;
   endfunction

   function automatic int local_array(int n);
      int b[2];
      int res;
      b[1] = n;
      res = b[n-n+1]++ * 100;
      return res + b[1];
   endfunction

   initial begin
      a[0] = 5; a[1] = 10; a[2] = 20; a[3] = 30;
      y = a[1]++;	`check(y, 10)	`check(a[1], 11)
      y = ++a[1];	`check(y, 12)	`check(a[1], 12)
      y = a[1]--;	`check(y, 12)	`check(a[1], 11)
      y = --a[1];	`check(y, 10)	`check(a[1], 10)

      i = 2;
      y = a[i]++;	`check(y, 20)	`check(a[2], 21)
      y = a[i+1]-- + 1;	`check(y, 31)	`check(a[3], 29)
      `check(a[0], 5)

      // The index is evaluated once.
      calls = 0;
      y = a[next(2)]++;	`check(y, 21)	`check(a[2], 22)
      `check(calls, 1)
      i = 0;
      y = a[i++]++;	`check(y, 5)	`check(a[0], 6)
      `check(i, 1)	`check(a[1], 10)

      // A narrow 4-state element, and an array that does not start at 0.
      v[1] = 4'hf; v[2] = 4'h3;
      n = v[1]++;	`check(n, 4'hf)	`check(v[1], 4'h0)	`check(v[2], 4'h3)
      n = --v[2];	`check(n, 4'h2)	`check(v[2], 4'h2)

      m[1][2] = 7; i = 1;
      y = m[i][i+1]++;	`check(y, 7)	`check(m[1][2], 8)

      r[0] = 0.5; r[1] = 2.5; i = 1;
      x = r[i]++;	`rcheck(x, 2.5)	`rcheck(r[1], 3.5)
      x = --r[i];	`rcheck(x, 2.5)	`rcheck(r[1], 2.5)
      x = ++r[0];	`rcheck(x, 1.5)	`rcheck(r[0], 1.5)
      x = r[next(1)]--;	`rcheck(x, 2.5)	`rcheck(r[1], 1.5)
      `check(calls, 2)

      `check(local_array(3), 304)

      if (!failed) $display("PASSED");
   end
endmodule
