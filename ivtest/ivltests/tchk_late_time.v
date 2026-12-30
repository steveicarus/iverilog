// The time of a timing violation must be exact late in a simulation too.
// With six digits, 4000000.125 ns would be reported as 4e+06.
`timescale 1ns/1ps
module ff(input D, input C);
  specify
    $setuphold(posedge C, D, 0.1, 0.05);
    $width(posedge C, 0.2);
  endspecify
endmodule

module t;
  reg D = 0, C = 0;
  ff u(D, C);
  initial begin
    #4000000.115 D = 1;
    #0.010 C = 1;
    #0.150 C = 0;
    #1 $finish(0);
  end
endmodule
