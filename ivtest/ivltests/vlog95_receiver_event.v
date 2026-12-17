// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module receiver(input a, output z);
   not (z,a);
   specify (a => z) = (11,18); endspecify
endmodule

module inverter(input d, output y);
   wire unused;
   receiver u(d,y), v(d,unused);
endmodule

module tb;
   reg source;
   wire out;
   inverter dut(source,out);
   integer changes = 0, rises = 0, falls = 0, errors = 0;
   integer deliveries = 0;

   // A shared source must still produce two different input events.
   always @(dut.u.a or dut.v.a) if ($time >= 1000) begin
      deliveries = deliveries + 1;
      case (deliveries)
        1: if ($time != 1007 || {dut.u.a, dut.v.a} !== 2'b10) errors = errors + 1;
        2: if ($time != 1013 || {dut.u.a, dut.v.a} !== 2'b11) errors = errors + 1;
        3: if ($time != 2007 || {dut.u.a, dut.v.a} !== 2'b01) errors = errors + 1;
        4: if ($time != 2013 || {dut.u.a, dut.v.a} !== 2'b00) errors = errors + 1;
      endcase
   end

   always @(dut.u.a) if ($time >= 1000) begin
      changes = changes + 1;
      if (($time != 1007 || dut.u.a !== 1'b1) &&
          ($time != 2007 || dut.u.a !== 1'b0)) begin
         $display("FAILED receiver at %0d a=%b", $time, dut.u.a);
         errors = errors + 1;
      end
   end
   always @(posedge dut.u.a) if ($time >= 1000) begin
      rises = rises + 1;
      if ($time != 1007) errors = errors + 1;
   end
   always @(negedge dut.u.a) if ($time >= 1000) begin
      falls = falls + 1;
      if ($time != 2007) errors = errors + 1;
   end
   // Check the path and output interconnect at the actual transitions.
   integer outputs = 0;
   always @(out) if ($time >= 1000) begin
      outputs = outputs + 1;
      if (!((outputs == 1 && $time == 1038 && out === 1'b0) ||
            (outputs == 2 && $time == 2031 && out === 1'b1))) begin
         $display("FAILED output at %0d out=%b", $time, out);
         errors = errors + 1;
      end
   end
   initial begin
      source = 0;
      $sdf_annotate("ivltests/vlog95_receiver_event.sdf",dut);
      #1000 source = 1;
      #1000 source = 0;
      #50;
      if (changes == 2 && rises == 1 && falls == 1 &&
          deliveries == 4 && outputs == 2 && errors == 0)
         $display("PASSED");
      else $display("FAILED changes=%0d rises=%0d falls=%0d deliveries=%0d outputs=%0d errors=%0d",
                    changes, rises, falls, deliveries, outputs, errors);
   end
endmodule
