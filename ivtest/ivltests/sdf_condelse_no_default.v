`timescale 1ps/1ps
module plain(input A,output Z,T);
  buf (Z,A),(T,A);
  specify (A => Z) = 3; (A => T) = 5; endspecify
endmodule
module tb;
  reg a;
  wire z,t;
  integer seen;
  plain u(a,z,t);
  initial begin
    seen=0; a=0;
    $sdf_annotate("ivltests/sdf_condelse_no_default.sdf",u);
    #100 a=1;
    #40 if (seen==2) $display("PASSED"); else $display("FAILED missing pin delay");
    $finish(0);
  end
  always @(z) if ($time>=100 && z===1 && $time==103) seen=seen+1;
  always @(t) if ($time>=100 && t===1 && $time==129) seen=seen+1;
endmodule
