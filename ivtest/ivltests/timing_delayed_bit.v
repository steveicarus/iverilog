`timescale 1ps/1ps
module cell_ff(input K,D,R,neighbor,output reg Q,output [8:5] dd,output [2:4] ctrl);
  reg n,m;
  assign dd[6]=neighbor, dd[5]=1'b0, ctrl[3]=1'b1;
  always @(posedge ctrl[2] or negedge ctrl[4])
    if (!ctrl[4]) Q <= 0; else Q <= dd[8];
  specify
    $setuphold(posedge K,posedge D,1,1,n,,,ctrl[2],dd[8]);
    $setuphold(posedge K,negedge D,1,1,m,,,ctrl[2],dd[8]);
    $setuphold(negedge K,posedge D,1,1,m,,,,dd[7]);
    $recrem(posedge R,posedge K,1,1,n,,,ctrl[4],ctrl[2]);
  endspecify
endmodule
module tb;
  reg k,d,r,neighbor;
  wire [8:5] dd;
  wire [2:4] ctrl;
  wire q;
  integer arrivals, forced, active;
  cell_ff dut(k,d,r,neighbor,q,dd,ctrl);
  always @(dd[8]) if ($time>10) begin
    if ($time != 30 || dd[8] !== 1) $fatal(1, "FAILED data delivery");
    arrivals=arrivals+1;
  end
  always @(ctrl[2]) if ($time>10) begin
    if ($time != 40 || ctrl[2] !== 1) $fatal(1, "FAILED clock delivery");
    arrivals=arrivals+1;
  end
  always @(ctrl[4]) if ($time>10) begin
    if (($time!=20 || ctrl[4]!==1) && ($time!=50 || ctrl[4]!==0)) $fatal(1, "FAILED reset delivery");
    arrivals=arrivals+1;
  end
  initial begin
    arrivals=0; k=0; d=0; r=0; neighbor=0;
    #15 neighbor=1;
    #1 if (dd!==4'b0010 || ctrl!==3'b010) $fatal(1, "FAILED neighbor or untouched bits");
    #4 r=1;
    #10 d=1;
    #1 if (dd!==4'b1110) $fatal(1, "FAILED shared or independent destination");
    if ($countdrivers(dut.dd[8],forced,active) || active != 1)
      $fatal(1, "FAILED shared data driver count %0d",active);
    if ($countdrivers(dut.ctrl[2],forced,active) || active != 1)
      $fatal(1, "FAILED shared clock driver count %0d",active);
    #9 k=1;
    #1 if (q!==1 || ctrl!==3'b111) $fatal(1, "FAILED sampled bit");
    #9 r=0;
    #1 if (q!==0 || arrivals!=4) $fatal(1, "FAILED reset or delivery count");
    else $display("PASSED");
    $finish(0);
  end
endmodule
