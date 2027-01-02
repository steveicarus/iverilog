// A delay set through VPI can be finer than the precision of its module.
// An omitted SDF field and an increment of zero keep it. A value in the SDF
// file is rounded, also when it is the delay that the path already has, and
// so is a real value that is written through VPI.
`timescale 1ns/10ps
module coarse_path(input A, output Y);
  assign Y = A;
  specify (A => Y) = (0,0); endspecify
endmodule

`timescale 1ps/1ps
module top;
  reg a;
  wire y;
  reg passed;
  coarse_path dut(a,y);

  task check(input [8*12-1:0] name, input integer d01, d10, d0z);
    begin
      if ($path_delay(0) !== d01 || $path_delay(1) !== d10 || $path_delay(2) !== d0z) begin
        $display("FAILED: %0s: got %0d %0d %0d, expected %0d %0d %0d", name,
                 $path_delay(0), $path_delay(1), $path_delay(2), d01, d10, d0z);
        passed = 0;
      end
    end
  endtask

  initial begin
    passed = 1;
    $set_path_delays(31);
    check("set", 31, 31, 31);

    // ABSOLUTE (31) () (34)
    $sdf_annotate("ivltests/sdf_iopath_finer_ticks.sdf", top);
    check("absolute", 30, 31, 30);

    // INCREMENT (0) () (10)
    $set_path_delays(31);
    $sdf_annotate("ivltests/sdf_iopath_finer_ticks_inc.sdf", top);
    check("increment", 31, 31, 40);

    // VPI reads the delays in effect, and what it writes replaces them.
    $set_path_delays(31);
    $rewrite_path_delays;
    check("rewrite", 30, 30, 30);

    // So nothing of the 34 is left here: 30 + 4, not 34 + 4.
    $sdf_annotate("ivltests/sdf_iopath_finer_ticks.sdf", top);
    $rewrite_path_delays;
    $sdf_annotate("ivltests/sdf_iopath_finer_ticks_add.sdf", top);
    check("add", 30, 30, 30);

    if (passed) $display("PASSED");
  end
endmodule
