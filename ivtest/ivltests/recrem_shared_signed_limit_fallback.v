// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module tb;
  reg clk, a, b, nfall, nlarge;
  wire dc_fall, da_fall, dc_large, da_large;
  specify
    $recrem(posedge a, negedge clk, -1,    176, nfall,,,  da_fall,dc_fall);
    $recrem(posedge b, posedge clk, -65,    65, nlarge,,, da_large,dc_large);
  endspecify
  initial begin
    clk=0; a=0; b=0; nfall=0; nlarge=0;
    #1;
    $rrc_population("tb",2);
    $rrc_watch("tb","recrem","a","posedge","clk","negedge",
               0,0,176,176,"nfall",1'b0,1,51);
    $rrc_watch("tb","recrem","b","posedge","clk","posedge",
               0,0,65,65,"nlarge",1'b0,1,52);
    $rrc_start;
    #9 clk=1;
    #40 clk=0;
    #1 a=1;
    #1 b=1;
    #1;
    if ({dc_fall,da_fall,dc_large,da_large} !== 4'b0101) begin
      $display("FAILED: delayed terminals lost a driver");
      $finish;
    end
    $rrc_finish;
    $finish(0);
  end
endmodule
