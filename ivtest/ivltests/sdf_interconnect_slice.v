// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
`timescale 1ps/1ps
module source(input [3:0] d, output [3:0] Q);
   assign Q = d;
endmodule
module sink(input [1:0] I, output [1:0] O);
   assign O = I;
endmodule
module pair(input [3:0] d, output [1:0] a, b);
   wire [3:0] bus;
   source src(d, bus);
   sink left(bus[2:1], a), peer(bus[2:1], b);
endmodule
module watch_word(input [1:0] word, output reg failed);
   parameter RISE = 20, FALL = 40;
   integer count;
   time expected_time;
   reg [1:0] expected_word;
   initial begin count = 0; failed = 0; end
   always @(word) if ($time > 0) begin
      count = count + 1;
      case (count)
        1: begin expected_time = RISE; expected_word = 2'b10; end
        2: begin expected_time = 30;   expected_word = 2'b11; end
        3: begin expected_time = FALL; expected_word = 2'b01; end
        4: begin expected_time = 50;   expected_word = 2'b00; end
        default: begin expected_time = 0; expected_word = 2'bxx; end
      endcase
      if ($time != expected_time || word !== expected_word) begin
         $display("FAILED %m change %0d at %0d: got %b, expected %b at %0d",
                  count, $time, word, expected_word, expected_time);
         failed = 1;
      end
   end
endmodule
module top;
   reg [3:0] d;
   wire [1:0] left_a, peer_a, left_b, peer_b;
   wire fail_la, fail_pa, fail_lb, fail_pb;
   pair a(d, left_a, peer_a), b(d, left_b, peer_b);
   watch_word #(25,47) a_left(left_a, fail_la);
   watch_word a_peer(peer_a, fail_pa);
   watch_word b_left(left_b, fail_lb);
   watch_word #(25,47) b_peer(peer_b, fail_pb);
   initial begin
      d = 0;
      #1 $sdf_annotate("ivltests/sdf_interconnect_slice.sdf", top);
      #19 d[2] = 1; #10 d[1] = 1; #10 d[2] = 0; #10 d[1] = 0;
      #10;
      if (a_left.count != 4 || a_peer.count != 4 || b_left.count != 4 || b_peer.count != 4)
         $display("FAILED event counts: %0d %0d %0d %0d",
                  a_left.count, a_peer.count, b_left.count, b_peer.count);
      else if ({fail_la,fail_pa,fail_lb,fail_pb} === 4'b0000) $display("PASSED");
      $finish;
   end
endmodule
