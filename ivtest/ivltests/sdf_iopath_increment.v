// An INCREMENT adds to the module path delays in effect. Each instance gets
// its delays from other SDF entries; every transition is then timed.
`timescale 1ps/1ps
module path(input a, output y);
  assign y = a;
  specify (a => y) = (10, 20, 30, 40, 50, 60); endspecify
endmodule

// The increments are smaller than the time precision of this one.
`timescale 1ns/100ps
module coarse(input a, output y);
  assign y = a;
  specify (a => y) = (1, 2); endspecify
endmodule

`timescale 1ps/1ps
module tb;
  localparam N = 10, STEPS = 13;
  reg a = 0, passed = 1;
  wire y0, y1, y2, y3, y4, y5, y6, y7, y8, y9;
  wire [N-1:0] y = {y9, y8, y7, y6, y5, y4, y3, y2, y1, y0};
  reg [N-1:0] was;
  integer start = 0, step = 0, idx;
  reg [31:0] seen [0:N*STEPS-1];

  path   one(a, y0), two(a, y1), six(a, y2), all(a, y3);
  path   sum(a, y4), part(a, y5), neg(a, y6), last(a, y7);
  path   range(a, y8);
  coarse ns(a, y9);

  always @(y) begin
    for (idx = 0; idx < N; idx = idx + 1)
      if (y[idx] !== was[idx]) seen[idx*STEPS + step] = $time - start;
    was = y;
  end

  task drive(input value);
    begin
      step = step + 1;
      start = $time;
      a = value;
      #5000;
    end
  endtask

  // In the order of the VPI and SDF lists: 01 10 0z z1 1z z0, 0x x1 1x x0 xz zx
  task check(input integer inst, input integer d01, d10, d0z, dz1, d1z, dz0,
             input integer d0x, dx1, d1x, dx0, dxz, dzx);
    begin
      one_delay(inst, 1, "01", d01); one_delay(inst, 2, "10", d10);
      one_delay(inst, 3, "0z", d0z); one_delay(inst, 4, "z1", dz1);
      one_delay(inst, 5, "1z", d1z); one_delay(inst, 6, "z0", dz0);
      one_delay(inst, 7, "0x", d0x); one_delay(inst, 8, "x1", dx1);
      one_delay(inst, 9, "1x", d1x); one_delay(inst, 10, "x0", dx0);
      one_delay(inst, 11, "xz", dxz); one_delay(inst, 12, "zx", dzx);
    end
  endtask

  task one_delay(input integer inst, input integer at, input [15:0] name,
                 input integer expected);
    if (seen[inst*STEPS + at] !== expected) begin
      $display("FAILED y[%0d] %s: %0d ps, expected %0d ps", inst, name,
               seen[inst*STEPS + at], expected);
      passed = 0;
    end
  endtask

  initial begin
    $sdf_annotate("ivltests/sdf_iopath_increment.sdf");
    $sdf_annotate("ivltests/sdf_iopath_increment_more.sdf");
    #5000;
    drive(1); drive(0); drive(1'bz); drive(1); drive(1'bz); drive(0);
    drive(1'bx); drive(1); drive(1'bx); drive(0);
    step = 0; a = 1'bx; #5000; step = 10;
    drive(1'bz); drive(1'bx);

    //       01   10   0z   z1   1z   z0   0x   x1   1x   x0   xz   zx
    check(0, 12,  22,  32,  42,  52,  62,  12,  42,  22,  62,  52,  42);
    check(1, 12,  23,  32,  42,  53,  63,  12,  42,  23,  63,  53,  42);
    check(2, 11,  22,  33,  44,  55,  66,  11,  44,  22,  66,  55,  44);
    check(3, 11,  22,  33,  44,  55,  66,  17,  48,  29,  70,  61,  52);
    // 10 - 20 + 50, and the fractions 0.4 + 0.4 + 0.4 + 7 of a tick. The
    // increments of xz and zx are the larger and the smaller of each pair:
    // 10 + 0.4 + 50 and 0.4 - 20 + 0.4.
    check(4, 40,  8,   40,  40,  8,   8,   40,  40,  8,   8,   60,  0);
    // An empty value adds nothing, nor do the X transitions that need it.
    check(5, 11,  20,  33,  44,  55,  66,  11,  44,  20,  60,  55,  44);
    // 5 - 8 is no delay for now, and 7 after 10 more in the second file.
    check(6, 7,   0,   7,   7,   0,   0,   7,   7,   0,   0,   0,   0);
    // An absolute delay after the increment replaces it.
    check(7, 3,   4,   3,   3,   4,   4,   3,   3,   4,   4,   4,   3);
    // Neither an increment out of range nor a list of four values counts.
    check(8, 10,  20,  30,  40,  50,  60,  10,  40,  20,  60,  50,  40);
    // 40 ps twice is a step of 100 ps, 20 ps twice is none.
    check(9, 1100, 2000, 1100, 1100, 2000, 2000,
             1100, 1100, 2000, 2000, 2100, 1000);
    if (passed) $display("PASSED");
    $finish(0);
  end
endmodule
