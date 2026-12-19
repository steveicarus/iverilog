// Check that vpi_handle_by_name() finds array words and the objects
// declared after arrays in the same scope.
module test;
   reg  [7:0] mem  [0:3];
   reg  [7:0] mem2 [1:4];
   wire [3:0] nets [2:3];
   real       rarr [0:1];
   reg  [7:0] big  [0:999];
   reg  [7:0] after;

   assign nets[2] = 4'd2;
   assign nets[3] = 4'd3;

   initial begin
      mem[0] = 0;
      mem2[1] = 1;
      rarr[1] = 1.0;
      big[0] = 0;
      after = 0;
      #1 $vpi_by_name_array;
   end
endmodule
