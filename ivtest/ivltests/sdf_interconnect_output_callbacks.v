// GitHub #2153. Watch both the output and its receiving net before
// annotating the connection from the child to the module output.
`timescale 1ps/1ps
module source(input a, output y);
   assign y = a;
   specify (a => y) = (0, 0); endspecify
endmodule

module interconnect_cell(input a, output y);
   source src(a, y);
endmodule

module top;
   reg drive;
   wire result;
   interconnect_cell dut(drive, result);
   integer errors;

   task check;
      input expected;
      input integer changes;
      begin
         if (result !== expected || $port_word_changes !== changes) begin
            $display("At %0d ps got %b and %0d changes, expected %b and %0d",
                     $time, result, $port_word_changes, expected, changes);
            errors = errors + 1;
         end
      end
   endtask

   initial begin
      errors = 0;
      $watch_port_word(result);
      $watch_port_word(dut.y);
      $sdf_annotate("ivltests/sdf_interconnect_scope_up.sdf", dut);
      drive = 0;
      #20 check(0, 2);

      // Both observers should follow the 7 ps rise and 13 ps fall.
      drive = 1;
      #6 check(0, 2);
      #2 check(1, 4);
      drive = 0;
      #12 check(1, 4);
      #2 check(0, 6);
      if (!errors) $display("PASSED");
   end
endmodule
