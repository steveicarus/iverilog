// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ns/1ps
module path_buffer(input A, output Y);
  buf (Y, A);
  specify
    (A => Y) = (0, 0);
  endspecify
endmodule

`timescale 1ps/1ps
module top;
  reg a;
  wire y1, y10;
  time rise1, rise10, fall1, fall10;
  path_buffer u1(a, y1);
  path_buffer u10(a, y10);

  always @(posedge y1)  rise1 = $time;
  always @(posedge y10) rise10 = $time;
  always @(negedge y1)  fall1 = $time;
  always @(negedge y10) fall10 = $time;

  initial begin
    a = 0;
    // Both files specify a 3.5 ps rise and a 500.5 ps fall.
    $sdf_annotate("ivltests/sdf_timescale_half_1fs.sdf", u1);
    $sdf_annotate("ivltests/sdf_timescale_half_10fs.sdf", u10);
    #10 a = 1;
    #10 a = 0;
    #510;
    if (rise1 !== 14 || rise10 !== 14)
      $display("FAILED rise at %0d and %0d ps, expected 14 ps", rise1, rise10);
    if (fall1 !== 521 || fall10 !== 521)
      $display("FAILED fall at %0d and %0d ps, expected 521 ps", fall1, fall10);
    if (rise1 === 14 && rise10 === 14 && fall1 === 521 && fall10 === 521)
      $display("PASSED");
  end
endmodule
