// Observe each receiver when fanout branches carry different annotated delays.
`timescale 1ps/1ps
module bus_driver(input [1:0] D, output [1:0] Q);
   assign Q = D;
endmodule
module bus_load(input [1:0] I, output [1:0] Q);
   assign Q = I;
endmodule

module test;
   reg [1:0] d;
   wire [1:0] bus, received, bypass;
   bus_driver src(d, bus);
   bus_load left(bus, received), peer(bus, bypass);

   reg [31:0] count[0:3], wanted[0:3];
   reg [31:0] arrival[0:63];
   reg level[0:63];
   integer errors, k;

   task want;
      input integer pin, when_ps;
      input value;
      integer idx;
      begin
         idx = 16*pin + wanted[pin];
         arrival[idx] = when_ps;
         level[idx] = value;
         wanted[pin] = wanted[pin] + 1;
      end
   endtask

   task check_pin;
      input integer pin;
      input value;
      integer idx;
      begin
         if ($time > 0) begin
            idx = 16*pin + count[pin];
            if (count[pin] >= wanted[pin] || $time != arrival[idx] || value !== level[idx]) begin
               $display("Wrong event on pin %0d at %0d ps: %b (event %0d)", pin, $time, value, count[pin]);
               errors = errors + 1;
            end
            count[pin] = count[pin] + 1;
         end
      end
   endtask

   always @(received[1]) check_pin(0, received[1]);
   always @(received[0]) check_pin(1, received[0]);
   always @(bypass[1])   check_pin(2, bypass[1]);
   always @(bypass[0])   check_pin(3, bypass[0]);

   initial begin
      errors = 0;
      for (k = 0; k < 4; k = k + 1) begin
         count[k] = 0;
         wanted[k] = 0;
      end
      want(0,25,1); want(0,43,0); want(0,62,1); want(0,83,0);
      want(0,154,1'bz); want(0,164,1'bx); want(0,174,0);
      want(1,34,1); want(1,56,0); want(1,71,1); want(1,93,0);
      want(1,111,1); want(1,133,0); want(1,158,1'bx); want(1,168,1'bz); want(1,178,0);
      want(2,20,1); want(2,40,0); want(2,60,1); want(2,80,0);
      want(2,100,1); want(2,101,0); want(2,156,1'bz); want(2,166,1'bx); want(2,176,0);
      want(3,23,1); want(3,43,0); want(3,60,1); want(3,80,0);
      want(3,100,1); want(3,120,0); want(3,150,1'bx); want(3,160,1'bz); want(3,170,0);

      d = 0;
      #1  $sdf_annotate("ivltests/sdf_interconnect_vector_bit.sdf", test);
      #19 d[1] = 1;
      // The rise already due at 25 ps must survive both writes.
      #2  $sdf_annotate("ivltests/sdf_interconnect_vector_paired.sdf", test);
      #1  d[0] = 1;
      #17 d[1] = 0;
      #3  d[0] = 0;
      #17 d = 3;
      #20 d = 0;
      // Reject the short pulse on bit 1 while bit 0 finishes its long pulse.
      #20 d = 3;
      #1  d[1] = 0;
      #19 d[0] = 0;
      // The two high bits now have distinct delays, and peer[0] stays undelayed.
      #20 $sdf_annotate("ivltests/sdf_interconnect_vector_four.sdf", test);
      #10 d = 2'bzx;
      #10 d = 2'bxz;
      #10 d = 0;
      #15;
      for (k = 0; k < 4; k = k + 1) begin
         if (count[k] != wanted[k]) begin
            $display("Pin %0d delivered %0d events, expected %0d", k, count[k], wanted[k]);
            errors = errors + 1;
         end
      end
      if (errors == 0) $display("PASSED");
      else $display("FAILED: %0d errors", errors);
   end
endmodule
