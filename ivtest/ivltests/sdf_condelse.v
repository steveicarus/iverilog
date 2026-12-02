`timescale 1ps/1ps
module scan_probe(CLK, D, SCE, Q);
  input CLK, D, SCE;
  output Q;
  reg Q;
  always @(posedge CLK) Q <= D;
  specify
    if (SCE == 1'b1) (posedge CLK => (Q +: D)) = (1, 1);
    ifnone (CLK => Q) = (5, 5);
  endspecify
endmodule

module tb;
  reg clk, data, enable;
  wire q;
  integer seen;
  scan_probe u(clk, data, enable, q);
  initial begin
    seen=0;
    $sdf_annotate("ivltests/sdf_condelse.sdf", u);
    $audit_default;
    clk = 0; data = 0; enable = 1;
    #10 clk = 1;
    #5 clk = 0;
    #20 data = 1;
    #65 clk = 1;
    #35 clk = 0;
    #15 enable = 0;
    #10 data = 0;
    #40 clk = 1;
    #50 if (seen == 2) $display("PASSED");
    else $display("FAILED missing pin delivery");
    $finish(0);
  end
  always @(q) if ($time > 90) begin
    if ((seen==0 && q===1 && $time==107) || (seen==1 && q===0 && $time==219)) seen=seen+1;
    else begin $display("FAILED delivery %0d %b",$time,q); $finish(1); end
  end
endmodule
