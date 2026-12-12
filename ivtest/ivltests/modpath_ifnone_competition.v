`timescale 1ps/1ps
module gated(input A, B, en_a, en_b, output Y);
  and (Y, A, B);
  specify
    if (en_a) (A => Y) = 17;
    ifnone (A => Y) = 3;
    if (en_b) (B => Y) = 11;
  endspecify
endmodule

module unpaired(input A, B, en_b, output Y);
  and (Y, A, B);
  specify
    if (en_b) (B => Y) = 11;
    ifnone (A => Y) = 3;
  endspecify
endmodule

module test;
  reg [1:0] pins;
  reg en_a, en_b, failed;
  wire yg, yu;
  gated g(pins[1], pins[0], en_a, en_b, yg);
  unpaired u(pins[1], pins[0], en_b, yu);
  reg shared_pin;
  wire yt;
  unpaired tied(shared_pin, shared_pin, en_b, yt);
  time tied_at;
  integer tied_events;
  always @(yt) begin tied_at = $time; tied_events = tied_events + 1; end
  time tg, tu;
  integer ng, nu;
  always @(yg) begin tg = $time; ng = ng + 1; end
  always @(yu) begin tu = $time; nu = nu + 1; end

  task check;
    input value;
    input time gated_at, unpaired_at;
    begin
      if (yg !== value || tg !== gated_at || ng !== 1) begin
        $display("FAILED gated: value %b at %0d (%0d events), expected %b at %0d", yg,tg,ng,value,gated_at);
        failed = 1;
      end
      if (yu !== value || tu !== unpaired_at || nu !== 1) begin
        $display("FAILED unpaired: value %b at %0d (%0d events), expected %b at %0d", yu,tu,nu,value,unpaired_at);
        failed = 1;
      end
      ng = 0; nu = 0;
    end
  endtask

  task check_tied;
    input value;
    input time expected_at;
    begin
      if (yt !== value || tied_at !== expected_at || tied_events !== 1) begin
        $display("FAILED tied: value %b at %0d (%0d events), expected %b at %0d",
                 yt, tied_at, tied_events, value, expected_at);
        failed = 1;
      end
      tied_events = 0;
    end
  endtask

  initial begin
    failed = 0; shared_pin = 0; pins = 0; en_a = 0; en_b = 1;
    #50; ng = 0; nu = 0;
    #50 pins = 3; #30 check(1,103,103);
    #20 pins = 0; #30 check(0,153,153);
    #20 pins[1] = 1; #0 pins[0] = 1; #30 check(1,203,203);
    #20 pins = 0; #30 check(0,253,253);
    #20 pins[0] = 1; #0 pins[1] = 1; #30 check(1,303,303);
    #20 pins = 0; #30 check(0,353,353);
    #19 pins[1] = 1; #1 pins[0] = 1; #30 check(1,411,411);
    #20 pins = 0; #30 check(0,453,453);
    #19 pins[0] = 1; #1 pins[1] = 1; #30 check(1,503,503);
    #20 pins = 0; #30 check(0,553,553);
    en_a = 1;
    #20 pins = 3; #30 check(1,611,603);
    #20 pins = 0; #30 check(0,661,653);
    en_a = 0; en_b = 0;
    #20 pins = 3; #30 check(1,703,703);
    en_b = 1;
    $sdf_annotate("ivltests/modpath_ifnone_competition.sdf", u);
    #20 pins = 0; #30 check(0,753,757);
    #20 pins = 3; #30 check(1,803,807);
    $sdf_annotate("ivltests/modpath_ifnone_competition.sdf", tied);
    tied_events = 0;
    #20 shared_pin = 1; #30 check_tied(1,857);

    // A scoped annotation can still write a path after a CELLTYPE error.
    // A wildcard must find both unpaired instances by their original type.
    // Replace only the fall delay and check that the 7 ps rise survives.
    $sdf_annotate("ivltests/modpath_ifnone_partial.sdf", test);
    #20 pins = 0; shared_pin = 0;
    #30 check(0,903,905);
    check_tied(0,905);
    #20 pins = 3; shared_pin = 1;
    #30 check(1,953,957);
    check_tied(1,957);
    if (!failed) $display("PASSED");
  end
endmodule
