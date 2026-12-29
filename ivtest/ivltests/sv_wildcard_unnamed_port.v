// Check that the .* wildcard skips ports that have no name.
module leaf(a[1:0], {b, c}, d, q);
   input [1:0] a;
   input b, c, d;
   output q;
   assign q = d;
endmodule

// The external name p is a port, but there is no signal p in the module.
module leaf2(d, q, .p(x));
   input d;
   output q, x;
   assign q = ~d;
   assign x = d;
endmodule

module test;
   reg [1:0] a = 2'b01;
   reg d;
   wire q, p;
   wire q2;

   leaf dut(.*);
   leaf2 dut2(.*, .q(q2));

   initial begin
      d = 1'b0;
      #1 if (q !== 1'b0 || q2 !== 1'b1 || p !== 1'b0) begin
	 $display("FAILED: d=%b q=%b q2=%b p=%b", d, q, q2, p);
	 $finish(0);
      end
      d = 1'b1;
      #1 if (q !== 1'b1 || q2 !== 1'b0 || p !== 1'b1) begin
	 $display("FAILED: d=%b q=%b q2=%b p=%b", d, q, q2, p);
	 $finish(0);
      end
      $display("PASSED");
   end
endmodule
