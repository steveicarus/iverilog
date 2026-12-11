// Whole-port INTERCONNECT must delay each receiving bit from its own edge.
`timescale 1ps/1ps
module bus_driver(input [1:0] D, output [1:0] Q);
   assign Q = D;
endmodule

module bus_load(input [1:0] I, output [1:0] Q);
   assign Q = I;
endmodule

module test;
   reg [1:0] d, expected;
   wire [1:0] bus, received, bypass;
   bus_driver src(d, bus);
   bus_load left(bus, received), peer(bus, bypass);
   reg failed;

   always @(received or expected) begin
      #0;
      if (received !== expected) begin
         $display("At %0d ps left=%b, expected %b", $time, received, expected);
         failed = 1;
      end
   end

   always @(bypass or d) begin
      #0;
      if (bypass !== d) begin
         $display("At %0d ps peer=%b, source=%b", $time, bypass, d);
         failed = 1;
      end
   end

   initial begin
      expected[1] = 0;
      #25 expected[1] = 1;
      #22 expected[1] = 0;
      #18 expected[1] = 1;
      #18 expected[1] = 0;
      #19 expected[1] = 1;
      #21 expected[1] = 0;
      #53 expected[1] = 1;
      #22 expected[1] = 0;
   end

   initial begin
      expected[0] = 0;
      #28 expected[0] = 1;
      #22 expected[0] = 0;
      #15 expected[0] = 1;
      #38 expected[0] = 0;
      #19 expected[0] = 1;
      #32 expected[0] = 0;
      #22 expected[0] = 1;
      #22 expected[0] = 0;
   end

   initial begin
      failed = 0;
      d = 0;
      #1 $sdf_annotate("ivltests/sdf_interconnect_vector_whole.sdf", test);
      #19 d[1] = 1;
      #3 d[0] = 1;
      #17 d[1] = 0;
      #3 d[0] = 0;
      #17 d[1] = 1;
      // The bit already due at 65 ps keeps its original 5 ps delay.
      #2 $sdf_annotate("ivltests/sdf_interconnect_vector_replace.sdf", test);
      #1 d[0] = 1;
      #17 d = 2'b01;
      #20 d = 2'b10;
      #20 d = 2'b01;
      #20 d = 2'b11;
      #1 d = 2'b01;
      #10 d = 0;
      #10 $sdf_annotate("ivltests/sdf_interconnect_vector_whole.sdf", test);
      // Count all changes reported on this port, including intermediate words
      // that can disappear before an HDL monitor resumes in the same tick.
      $watch_port_word(left.I);
      #10 d = 3;
      #20 d = 0;
      #10;
      if ($port_word_changes != 2) begin
         $display("Two bus updates caused %0d receiver word changes", $port_word_changes);
         failed = 1;
      end
      if (!failed) $display("PASSED");
   end
endmodule
