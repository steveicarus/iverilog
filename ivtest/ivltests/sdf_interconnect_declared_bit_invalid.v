`timescale 1ps/1ps
module bit_src(input D, output Y); assign Y = D; endmodule
module bit_load(input A, output Y); buf (Y, A); endmodule
module test;
   reg d;
   wire bus, q, other;
   integer errors, target_events, peer_events;
   bit_src src(d, bus);
   bit_load sink(bus, q), peer(bus, other);
   initial begin
      errors = 0;
      target_events = 0;
      peer_events = 0;
      d = 0;
      #1 $sdf_annotate("ivltests/sdf_interconnect_declared_bit_invalid.sdf", test);
      if (!$check_increment_pair(5, 7)) errors = errors + 1;
      #19 d = 1;
      #20 d = 0;
      #20;
      if (target_events == 2 && peer_events == 2 && errors == 0)
         $display("PASSED");
      else $display("FAILED: target %0d peer %0d errors %0d",
                    target_events, peer_events, errors);
   end
   always @(q) if ($time > 1) begin
      target_events = target_events + 1;
      if (!(q === 1'b1 && $time == 25 || q === 1'b0 && $time == 47)) begin
         $display("Wrong target delivery %b at %0d ps", q, $time);
         errors = errors + 1;
      end
   end
   always @(other) if ($time > 1) begin
      peer_events = peer_events + 1;
      if (!(other === 1'b1 && $time == 20 || other === 1'b0 && $time == 40)) begin
         $display("Wrong peer delivery %b at %0d ps", other, $time);
         errors = errors + 1;
      end
   end
endmodule
