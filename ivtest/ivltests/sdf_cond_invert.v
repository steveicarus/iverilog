`timescale 1ns/1ps
module probe(input a, b, output y);
  assign y = a ^ b;
  specify
    if (b)  (a => y) = (1, 1);
    if (~b) (a => y) = (1, 1);
    if (a)  (b => y) = (1, 1);
    ifnone  (b => y) = (1, 1);
  endspecify
endmodule

module follower(input a, output y);
  buf (y, a);
  specify
    (a => y) = (0.71, 0.83);
  endspecify
endmodule

`timescale 1ps/1ps
module top;
  reg a, b;
  wire y, left_y, peer_y;
  probe x(a, b, y);
  follower left(a, left_y), peer(a, peer_y);
  time y_at, left_at, peer_at;
  integer failures;
  always @(y) y_at = $time;
  always @(left_y) left_at = $time;
  always @(peer_y) peer_at = $time;

  task drive;
    input change_b, level;
    input integer delay_ps;
    time start, previous_left, previous_peer;
    begin
      start = $time;
      previous_left = left_at;
      previous_peer = peer_at;
      if (change_b) b = level;
      else a = level;
      #2000;
      if (y !== (a ^ b) || y_at !== start + delay_ps) begin
        $display("FAILED a=%b b=%b y=%b at %0d, expected %0d", a, b, y, y_at, start + delay_ps);
        failures = failures + 1;
      end
      if (change_b) begin
        if (left_at !== previous_left || peer_at !== previous_peer) begin
          $display("FAILED follower or peer changed on b at %0d", start);
          failures = failures + 1;
        end
      end else begin
        if (left_y !== a || left_at !== start + (level ? 610 : 690)) begin
          $display("FAILED following CELL at %0d after source at %0d", left_at, start);
          failures = failures + 1;
        end
        if (peer_y !== a || peer_at !== start + (level ? 710 : 830)) begin
          $display("FAILED unannotated peer at %0d after source at %0d", peer_at, start);
          failures = failures + 1;
        end
      end
    end
  endtask

  initial begin
    failures = 0;
    a = 0;
    b = 0;
    $sdf_annotate("ivltests/sdf_cond_invert.sdf", top);
    #2000;
    drive(0, 1, 270);
    drive(0, 0, 340);
    drive(1, 1, 370);
    drive(0, 1, 540);
    drive(0, 0, 210);
    drive(1, 0, 450);
    drive(0, 1, 270);
    drive(1, 1, 440);
    drive(1, 0, 420);
    if (failures == 0) $display("PASSED");
  end
endmodule
