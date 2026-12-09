// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps

module src(input d, output q);
  assign q = d;
endmodule

module sink(inout i, output q);
  buf (q, i);
endmodule

module test;
  reg value;
  wire bus, left_q, peer_q;
  src source(value, bus);
  sink left(bus, left_q), peer(bus, peer_q);

  time left_rise, left_fall, peer_rise, peer_fall;
  always @(posedge left_q) left_rise = $time;
  always @(negedge left_q) left_fall = $time;
  always @(posedge peer_q) peer_rise = $time;
  always @(negedge peer_q) peer_fall = $time;

  initial begin
    value = 0;
    #1 $sdf_annotate("ivltests/sdf_interconnect_inout_load.sdf", test);
    #19 value = 1;
    #20 value = 0;
    #10;
    $display("left %0d %0d", left_rise, left_fall);
    $display("peer %0d %0d", peer_rise, peer_fall);
  end
endmodule
