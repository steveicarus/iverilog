// Check the VPI object of a SystemVerilog string variable.
module test;
   string s = "hello";

   initial begin
      $vpi_string_var;
      #2 $display("at %0t s=%s", $time, s);
   end
endmodule
