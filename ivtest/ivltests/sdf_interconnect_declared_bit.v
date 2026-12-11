`timescale 1ps/1ps
module driver(input [1:0] d, output [5:4] q); assign q = d; endmodule
module pin(input i, output q); buf(q,i); endmodule
module load(input [0:1] i, output a, b); buf(a,i[0]), (b,i[1]); endmodule

module top;
   reg [1:0] d;
   wire [1:0] bus;
   wire a, b, s, n, c, e;
   driver src(d, bus);
   pin pick(bus[1], a), neighbor(bus[0], b);
   pin sender(d[1], s), spare(d[0], n);
   load receiver({s,n}, c, e);
   integer errors, samples;

   // Written to src.q[5] on the way to pick, and to receiver.i[0]
   // from sender. Each neighbor has independent edges and no SDF delay.
   task delivery;
      input value;
      input integer rise_ps, fall_ps;
      begin
         if ($time > 1) begin
            samples = samples + 1;
            if (!(value === 1'b1 && $time == rise_ps ||
                  value === 1'b0 && $time == fall_ps)) begin
               $display("Wrong delivery %b at %0d ps (rise %0d, fall %0d)",
                        value, $time, rise_ps, fall_ps);
               errors = errors + 1;
            end
         end
      end
   endtask
   always @(a) delivery(a,25,47);
   always @(b) delivery(b,23,43);
   always @(c) delivery(c,29,51);
   always @(e) delivery(e,23,43);
   initial begin
      d = 0;
      errors = 0;
      samples = 0;
      #1 $sdf_annotate("ivltests/sdf_interconnect_declared_bit.sdf", top);
      #19 d[1] = 1;
      #3  d[0] = 1;
      #17 d[1] = 0;
      #3  d[0] = 0;
      #20;
      if (samples == 8 && errors == 0) $display("PASSED");
      else $display("FAILED: %0d deliveries, %0d errors", samples, errors);
   end
endmodule
