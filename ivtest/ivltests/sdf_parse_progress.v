`timescale 1ps/1ps
module progress_cell(input A, output Y);
  buf (Y, A);
  specify
    (A => Y) = (41, 43);
  endspecify
endmodule

module top;
  reg a;
  wire x, y, z;
  progress_cell first(a, x), middle(a, y), last_cell(a, z);

  always @(x) if ($time >= 100) $display("PIN first %b %0t", x, $time);
  always @(y) if ($time >= 100) $display("PIN middle %b %0t", y, $time);
  always @(z) if ($time >= 100) $display("PIN last_cell %b %0t", z, $time);

  initial begin
    a = 0;
    $sdf_annotate("ivltests/sdf_parse_progress.sdf", top);
    $path_delays;
    #100 a = 1;
    #100 a = 0;
    #60 $sdf_annotate("ivltests/sdf_parse_progress_next.sdf", top);
    $path_delays;
    #40 a = 1;
    #100 a = 0;
    #100 $finish(0);
  end
endmodule
