`timescale 1ns/10ps
module coarse_path(input A, output Y);
  assign Y = A;
  specify (A => Y) = (0,0); endspecify
endmodule

`timescale 1ps/1ps
module top;
  reg a;
  wire y;
  integer events, errors;
  reg event_ok;
  coarse_path dut(a,y);

  always @(y) if ($time >= 100) begin
    case (events)
      0: event_ok = y === 1'bx && $time == 131;
      1: event_ok = y === 1'b1 && $time == 237;
      2: event_ok = y === 1'b0 && $time == 360;
      default: event_ok = 0;
    endcase
    events = events + 1;
    if (!event_ok) begin
      $display("FAIL event %0d at %0d value %b",events,$time,y);
      errors = errors + 1;
    end
  end

  initial begin
    a = 0;
    errors = 0;
    events = 0;
    if (!$path_ticks(1)) errors = errors + 1;
    $sdf_annotate("ivltests/sdf_iopath_partial_ticks.sdf",top);
    if (!$path_ticks(0)) errors = errors + 1;
    #100 a = 1'bx;
    #100 a = 1;
    #100 a = 0;
    #100;
    // The second field exceeds the simulation tick range. The first
    // field in the same record must not overwrite its stored delay.
    $sdf_annotate("ivltests/sdf_iopath_partial_range.sdf",top);
    if (!$path_ticks(0)) errors = errors + 1;
    if (events == 3 && errors == 0) $display("PASSED");
    else $display("FAIL events %0d errors %0d",events,errors);
    $finish(0);
  end
endmodule
