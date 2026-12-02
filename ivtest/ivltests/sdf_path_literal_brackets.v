`timescale 1ps/1ps
module paths(input \A[1] , output \Z[1] , output \Q[1] );
  buf (\Z[1] ,\A[1] ),(\Q[1] ,\A[1] );
  specify
    (\A[1] => \Z[1] ) = (7,11);
    (posedge \A[1] => (\Q[1] +: \A[1] )) = 5;
  endspecify
endmodule
module tb;
  reg a;
  wire z,q;
  integer seen;
  paths dut(a,z,q);
  initial begin
    seen=0; a=0;
    $sdf_annotate("ivltests/sdf_path_literal_brackets.sdf",dut);
    #100 a=1; #100 a=0; #80;
    if (seen==3) $display("PASSED"); else $display("FAILED missing pin delivery");
    $finish(0);
  end
  always @(z) if (($time==131 && z===1) || ($time==237 && z===0)) seen=seen+1;
  always @(q) if ($time==141 && q===1) seen=seen+1;
endmodule
