`timescale 1ps/1ps

// The bystander has identical port names and paths but a different CELLTYPE.
`define PROBE_BODY \
  buf (Y[0], A[5]); \
  buf (Y[1], A[4]); \
  specify \
    (A[5] => Y[0]) = (3, 5); \
    if (EN) (A[4] => Y[1]) = (7, 11); \
    ifnone (A[4] => Y[1]) = (13, 17); \
  endspecify

module probe(input [4:5] A, input EN, output [1:0] Y);
  `PROBE_BODY
endmodule
module bystander(input [4:5] A, input EN, output [1:0] Y);
  `PROBE_BODY
endmodule
`undef PROBE_BODY

module tb;
  reg [4:5] a;
  reg en;
  wire [1:0] y0, y1, y2;
  probe u0(a, en, y0), u1(a, en, y1);
  bystander u2(a, en, y2);

`ifdef ANNOTATE_SELECTED_DEFAULT
  localparam default_rise = 31, default_fall = 37;
`else
  localparam default_rise = 13, default_fall = 17;
`endif
  reg [31:0] counts[0:5];
  integer errors, idx;

  task observe;
    input integer owner, lane;
    input value;
    integer channel, seq, expected;
    begin
      if ($time >= 100) begin
        channel = 2 * owner + lane;
        seq = counts[channel];
        if (lane == 0) expected = (seq % 2 == 0) ? 3 : 5;
        else if (seq < 2) expected = (seq == 0) ? 7 : 11;
        else if (owner == 2) expected = (seq == 2) ? 13 : 17;
        else expected = (seq == 2) ? default_rise : default_fall;
        expected = 100 * (seq + 1) + expected;
        if ($test$plusargs("trace"))
          $display("pin u%0d Y[%0d] %b %0d", owner, lane, value, $time);
        if (seq >= 4 || value !== (seq % 2 == 0) || $time != expected) begin
          $display("FAILED u%0d.Y[%0d] event %0d value %b at %0d expected time %0d",
                   owner, lane, seq, value, $time, expected);
          errors = errors + 1;
        end
        counts[channel] = seq + 1;
      end
    end
  endtask

  always @(y0[0]) observe(0, 0, y0[0]);
  always @(y0[1]) observe(0, 1, y0[1]);
  always @(y1[0]) observe(1, 0, y1[0]);
  always @(y1[1]) observe(1, 1, y1[1]);
  always @(y2[0]) observe(2, 0, y2[0]);
  always @(y2[1]) observe(2, 1, y2[1]);

  initial begin
    errors = 0;
    for (idx = 0; idx < 6; idx = idx + 1) counts[idx] = 0;
    a = 0; en = 1;
    #40;
`ifdef ANNOTATE_SELECTED_DEFAULT
    $sdf_annotate("ivltests/sdf_selected_condelse.sdf", tb);
    $check_bit_delays(errors);
`endif
    #60 a = 3;
    #100 a = 0;
    #50 en = 0;
    #50 a = 3;
    #100 a = 0;
    #60;
    for (idx = 0; idx < 6; idx = idx + 1)
      if (counts[idx] != 4) begin
        $display("FAILED channel %0d saw %0d of 4 events", idx, counts[idx]);
        errors = errors + 1;
      end
    if (errors == 0) $display("PASSED");
  end
endmodule
