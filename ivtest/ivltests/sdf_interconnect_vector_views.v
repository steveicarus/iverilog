// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
// A query before SDF must not change which pins receive the delays.
`timescale 1ps/1ps
module bus_driver(input [1:0] data, output [1:0] Q);
   assign Q = data;
endmodule

module bus_load(input [1:0] I, output [1:0] observed);
   assign observed = I;
endmodule

module test;
   reg [1:0] d, expected;
   reg failed;
   wire [1:0] bus, selected, bypass;
   bus_driver src(d, bus);
   bus_load left(bus, selected), peer(bus, bypass);

   always @(selected or expected or bypass or d) begin
      #0;
      if (selected !== expected || bypass !== d) begin
         $display("FAIL at %0d ps: left=%b expected=%b peer=%b source=%b",
                  $time, selected, expected, bypass, d);
         failed = 1;
      end
   end

   initial begin
      expected = 0;
      #2 expected = 3;
      #1 expected = 0;
      #25 expected[0] = 1;
      #3  expected[1] = 1;
      #15 expected[0] = 0;
      #7  expected[1] = 0;
      #9  expected = 3;
      #21 expected = 0;
      #11 expected[0] = 1;
      #9  expected[1] = 1;
      #11 expected = 0;
   end

   initial begin
      failed = 0;
      d = 0;
      #1 $check_vector_path(-1, 0, 0);
      #1 d = 3;
      #1 d = 0;
      #1 $sdf_annotate("ivltests/sdf_interconnect_vector_views_bit.sdf", test);
      $check_vector_path(0, 0, 0);
      $check_vector_path(1, 11, 13);
      $sdf_annotate("ivltests/sdf_interconnect_vector_whole.sdf", test);
      $check_vector_path(-1, 5, 7);
      $check_vector_path(0, 5, 7);
      $check_vector_path(1, 5, 7);
      $sdf_annotate("ivltests/sdf_interconnect_vector_views_bit.sdf", test);
      $check_vector_path(0, 5, 7);
      $check_vector_path(1, 11, 13);
      #16 d[1] = 1;
      #3  d[0] = 1;
      #17 d[1] = 0;
      // The falling edge launched at 40 ps must still arrive at 53 ps.
      #2 $write_vector_path(-1, 2, 3);
      $check_vector_path(-1, 2, 3);
      $check_vector_path(0, 2, 3);
      $check_vector_path(1, 2, 3);
      #1  d[0] = 0;
      #17 d = 3;
      #20 d = 0;
      // Increment each bit from its own delay, then replace only the fall.
      #4 $write_vector_path(1, 11, 13);
      $sdf_annotate("ivltests/sdf_interconnect_vector_views_update.sdf", test);
      $check_vector_path(0, 4, 4);
      $check_vector_path(1, 13, 4);
      #6 d = 3;
      #20 d = 0;
      #5 if (!failed && $vector_paths_ok) $display("PASSED");
   end
endmodule
