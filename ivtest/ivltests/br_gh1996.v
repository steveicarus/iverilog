// Check that loops with their own variable can be used next to explicitly
// automatic variables in a block that is static by default.
module test;

   logic [3:0] a;
   logic [7:0] m [4];
   logic [2:0] cnt;
   logic [9:0] sum, tri_sum;
   int	       total = 0;
   int	       r;
   bit	       failed = 1'b0;

`define check(expr, val) \
   if ((expr) !== (val)) begin \
      $display("FAILED(%0d): got %0d, expected %0d", `__LINE__, (expr), (val)); \
      failed = 1'b1; \
   end

   always_comb begin
      automatic logic [2:0] n = 0;
      for (int i = 0; i < 4; i++) n = n + a[i];
      cnt = n;
   end

   always_comb begin
      automatic logic [9:0] x = 0;
      automatic logic [9:0] y = 0;
      foreach (m[i]) x = x + m[i];
      outer: for (int i = 3; i >= 0; i--)
	for (int j = 0; j <= i; j++) y = y + m[j];
      sum = x;
      tri_sum = y;
   end

   for (genvar g = 0; g < 2; g++) begin : gen
      logic [7:0] q;
      always @* begin
	 automatic logic [7:0] x = g;
	 begin : inner
	    for (int i = 0; i <= g; i++) x = x + a;
	 end
	 q = x;
      end
   end

   task count(input int k, output int o);
      begin
	 automatic int x = 0;
	 lbl: for (int i = 0; i < 10; i++) begin
	    if (i == k) disable lbl;
	    #1 x += 10;
	 end
	 for (int i = 0; i < 10; i++) begin
	    if (i == 0) continue;
	    if (i == k) break;
	    x += 1;
	 end
	 o = x;
	 for (int i = 0; i < 10; i++) if (i == k) return;
      end
      `check(0, 1)
   endtask

	// The storage of the block is allocated for each entry.
   task overlap(input int k);
      begin
	 automatic int x = k;
	 for (int i = 0; i < 3; i++) #2 total += 100 * x + i;
      end
   endtask

   initial begin
      a = 4'b1011;
      m[0] = 1; m[1] = 2; m[2] = 3; m[3] = 200;
      #1;
      `check(cnt, 3'd3)
      `check(sum, 10'd206)
      `check(tri_sum, 10'd216)
      `check(gen[0].q, 8'd11)
      `check(gen[1].q, 8'd23)
      a = 4'b0100;
      #1;
      `check(cnt, 3'd1)
      `check(gen[1].q, 8'd9)
      m[1] = 12;
      #1;
      `check(sum, 10'd216)
      `check(tri_sum, 10'd246)

      count(3, r);
      `check(r, 32)
      count(2, r);
      `check(r, 21)
      fork
	 overlap(1);
	 #1 overlap(2);
      join
      `check(total, 906)

      if (!failed) $display("PASSED");
   end

endmodule
