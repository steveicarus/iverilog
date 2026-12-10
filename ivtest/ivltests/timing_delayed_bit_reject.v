`timescale 1ps/1ps
module tb;
  reg k,d,e;
  wire [5:4] dd;
  specify
    $setuphold(posedge k,posedge d,1,1,,,,,dd[5]);
`ifdef BAD_INDEX
    $setuphold(posedge k,posedge d,1,1,,,,,dd[3]);
`elsif WIDE_INDEX
    $setuphold(posedge k,posedge d,1,1,,,,,dd[128'h10000000000000000000000000000005]);
`else
    $setuphold(posedge k,posedge e,1,1,,,,,dd[5]);
`endif
  endspecify
endmodule
