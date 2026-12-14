// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module shared(input C, input [4:5] D, output [1:0] copies);
  reg n0, n1, n2, ns;
  initial begin n0 = 0; n1 = 0; n2 = 0; ns = 0; end
  specify
    // D[5] also drives a standalone check, which prevents a signed shift.
    $setup(posedge D[5], posedge C, 2, ns);
    $setuphold(posedge C, negedge D[5], 12, 4, n0,,,,copies[0]);
    // Both edges of D[4] share one delayed bit but have independent limits.
    $setuphold(posedge C, negedge D[4], 12, 4, n1,,,,copies[1]);
    $setuphold(posedge C, posedge D[4], 12, 4, n2,,,,copies[1]);
  endspecify
endmodule

module top;
  reg C;
  reg [1:0] D;
  wire [1:0] copies;
  time shared_at, separate_at;
  integer failures;
  shared u(C, D, copies);
  always @(copies[0]) shared_at = $time;
  always @(copies[1]) separate_at = $time;
  task check_pins;
    input level;
    input time source_time;
    begin
      if (copies[0] !== level || shared_at !== source_time) begin
        $display("FAILED shared bit at %0d value %b", shared_at, copies[0]);
        failures = failures + 1;
      end
      if (copies[1] !== level || separate_at !== source_time + 5) begin
        $display("FAILED independent bit at %0d value %b", separate_at, copies[1]);
        failures = failures + 1;
      end
    end
  endtask
  initial begin
    C = 0; failures = 0;
    $sdf_annotate("ivltests/setuphold_data_bit_shared.sdf",u);
    #1;
    $shc_population("top.u", 4);
    $shc_watch("top.u","setup","C","posedge","D[5]","posedge",2,2,"ns",1'b0,0);
    $shc_watch("top.u","setuphold","C","posedge","D[5]","negedge",12,12,4,4,"n0",1'b0,0);
    $shc_watch("top.u","setuphold","C","posedge","D[4]","negedge",12,12,-4,0,"n1",1'b0,0);
    $shc_watch("top.u","setuphold","C","posedge","D[4]","posedge",12,12,4,4,"n2",1'b0,0);
    $shc_start;
    #19 D = 0;
    #8 check_pins(0,20);
    #12 D = 3;
    #8 check_pins(1,40);
    if (failures == 0) $shc_finish;
    $finish(0);
  end
endmodule
