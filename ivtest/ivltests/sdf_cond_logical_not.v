// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module gated_path(input A, E, output Y);
  buf (Y, A);
  specify
    if (!E) (A => Y) = (1, 2);
    if (E)  (A => Y) = (3, 4);
  endspecify
endmodule

module top;
  reg A, E;
  wire Y;
  time arrival;
  integer failures;

  gated_path u(A, E, Y);
  always @(Y) arrival = $time;

  task drive;
    input level;
    input integer delay_ps;
    time expected;
    begin
      expected = $time + delay_ps;
      A = level;
      #50;
      if (Y !== level || arrival !== expected) begin
        $display("FAILED E=%b Y=%b at %0d, expected %b at %0d",
                 E, Y, arrival, level, expected);
        failures = failures + 1;
      end
    end
  endtask

  initial begin
    failures = 0;
    A = 0;
    E = 0;
    $sdf_annotate("ivltests/sdf_cond_logical_not.sdf", top);
    #50;
    drive(1, 11);
    drive(0, 13);
    E = 1;
    #10;
    drive(1, 17);
    drive(0, 19);
    if (failures == 0) $display("PASSED");
  end
endmodule
