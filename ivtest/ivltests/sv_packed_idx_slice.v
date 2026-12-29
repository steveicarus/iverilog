// Check indexed part selects with a variable base that select elements of
// a packed array with more than one dimension.
module test;

   reg [3:0][7:0]	   d;	// Descending
   reg [0:3][7:0]	   u;	// Ascending
   reg [5:2][7:0]	   o;	// Does not end at 0
   reg [1:-2][7:0]	   n;	// Has negative indices
   reg [1:0][3:0][7:0]	   t;	// Three dimensions
   reg [1:0][0:3][7:0]	   tu;
   reg [3:0][3:0]	   m [1:0];
   bit [3:0][7:0]	   b;

   integer		   k;
   reg [1:0]		   us;	// Unsigned and narrow
   reg signed [2:0]	   ss;
   reg			   failed = 1'b0;

   wire [15:0]		   w = d[k +: 2];

`define check(expr, val) \
   if ((expr) !== (val)) begin \
      $display("FAILED(%0d): got %h, expected %h", `__LINE__, (expr), (val)); \
      failed = 1'b1; \
   end

   function [15:0] get(input [3:0][7:0] val, input integer idx);
      get = val[idx +: 2];
   endfunction
   localparam [15:0] C = get(32'h44332211, 2);

   initial begin
      d  = 32'h44332211;
      u  = 32'h11223344;
      o  = 32'h55443322;
      n  = 32'h44332211;
      t  = 64'h8877665544332211;
      tu = 64'h1122334455667788;
      m[1] = 16'h4321;
      b  = 32'h44332211;

      // Read
      k = 1;
      #1 `check(w, 16'h3322)
      `check(d[k +: 2], 16'h3322)
      `check(d[k +: 1], 8'h22)
      `check(d[k +: 3], 24'h443322)
      `check(b[k +: 2], 16'h3322)
      `check($bits(d[k +: 2]), 16)
      `check(u[k +: 2], 16'h2233)
      `check(t[0][k +: 2], 16'h3322)
      `check(t[1][k +: 2], 16'h7766)
      `check(tu[1][k +: 2], 16'h2233)
      `check(tu[0][k +: 2], 16'h6677)
      `check(m[k][k +: 2], 8'h32)
      `check(get(d, 0), 16'h2211)
      `check(C, 16'h4433)
      k = 2;
      `check(d[k -: 2], 16'h3322)
      `check(u[k -: 2], 16'h2233)
      `check(t[1][k -: 2], 16'h7766)
      `check(tu[1][k -: 2], 16'h2233)
      `check(o[k +: 2], 16'h3322)
      k = 5;
      `check(o[k -: 2], 16'h5544)
      k = -2;
      `check(n[k +: 2], 16'h2211)
      k = 1;
      `check(n[k -: 2], 16'h4433)
      us = 2;
      `check(d[us +: 2], 16'h4433)
      `check(d[us -: 2], 16'h3322)
      `check(u[us +: 2], 16'h3344)
      ss = -1;
      `check(n[ss +: 2], 16'h3322)

      // Read, partly or completely out of range.
      us = 0;
      `check(d[us -: 2], 16'h11xx)
      us = 3;
      `check(d[us +: 2], 16'hxx44)
      `check(u[us +: 2], 16'h44xx)
      k = 4;
      `check(d[k +: 2], 16'hxxxx)
      k = -1;
      `check(d[k +: 2], 16'h11xx)
      k = 'bx;
      `check(d[k +: 2], 16'hxxxx)

      // Write
      k = 1;
      d = 32'h0;	 d[k +: 2] = 16'haabb;		`check(d, 32'h00aabb00)
      b = 32'h0;	 b[k +: 2] = 16'haabb;		`check(b, 32'h00aabb00)
      u = 32'h0;	 u[k +: 2] = 16'haabb;		`check(u, 32'h00aabb00)
      t = 64'h0;	 t[1][k +: 2] = 16'haabb;	`check(t, 64'h00aabb00_00000000)
      tu = 64'h0;	 tu[0][k +: 2] = 16'haabb;	`check(tu, 64'h00000000_00aabb00)
      m[1] = 16'h0;	 m[1][k +: 2] = 8'hab;		`check(m[1], 16'h0ab0)
      n = 32'h0;	 n[k -: 2] = 16'haabb;		`check(n, 32'haabb0000)
      k = 3;
      d = 32'h0;	 d[k -: 2] = 16'haabb;		`check(d, 32'haabb0000)
      u = 32'h0;	 u[k -: 2] = 16'haabb;		`check(u, 32'h0000aabb)
      o = 32'h0;	 o[k +: 2] = 16'haabb;		`check(o, 32'h00aabb00)

      // Nonblocking, and a compound assignment.
      k = 2;
      d = 32'h0;	 d[k +: 2] <= 16'haabb;
      #1 `check(d, 32'haabb0000)
      d[k +: 2] += 16'h0101;
      `check(d, 32'habbc0000)

      // Write, partly or completely out of range.
      k = 3;
      d = 32'h0;	 d[k +: 2] = 16'haabb;		`check(d, 32'hbb000000)
      us = 0;
      d = 32'h0;	 d[us -: 2] = 16'haabb;		`check(d, 32'h000000aa)
      k = 4;
      d = 32'h0;	 d[k +: 2] = 16'haabb;		`check(d, 32'h0)
      k = 'bx;
      d = 32'h0;	 d[k +: 2] = 16'haabb;		`check(d, 32'h0)

      if (!failed) $display("PASSED");
   end

endmodule
