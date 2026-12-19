`timescale 1ns/1ps
module bench;
  reg clk = 0;
  reg [64:0] value = 65'h10000000000000000;
  reg [3:0] four_state = 0;
  event pulse;
  real real_value = 1.25;
  parameter real REAL_PARAMETER = -3.5;
  typedef enum logic [1:0] { IDLE, ACTIVE, DONE } state_t;
  state_t state = IDLE;
  fst_alias_leaf aliases(clk);
  integer i, cycles;
  always #5 clk = ~clk;
  always @(posedge clk) value <= value + 1;
  initial begin
    $dumpfile("async.fst");
    $dumpvars(0, bench);
    cycles = $test$plusargs("zero") ? 0 : 2000;
    if ($test$plusargs("limit")) $dumplimit(4096);
    for (i = 0; i < cycles; i = i + 1) begin
      @(negedge clk);
      four_state = i % 2 ? 4'bx01z : 4'bz10x;
      -> pulse;
      real_value = i * 0.25;
      case (i % 3)
        0: state = IDLE;
        1: state = ACTIVE;
        2: state = DONE;
      endcase
      if ($test$plusargs("off") && i == 500) $dumpoff;
      if ($test$plusargs("off") && i == 1000) $dumpon;
      if ($test$plusargs("late-limit") && i == 700) $dumplimit(4096);
      if ($test$plusargs("late") && i == 700) $dumpvars(0, bench);
      if ($test$plusargs("zero-limit") && i % 31 == 0) $dumplimit(0);
      if ($test$plusargs("negative-limit") && i % 31 == 0) $dumplimit(-1);
      // Explicit block boundaries exercise worker reuse and close/drain.
      #1;
      if (i % 17 == 0) $dumpflush;
    end
    if (value !== 65'h10000000000000000 + cycles) $fatal(1, "counter mismatch");
    $finish;
  end
endmodule

module fst_alias_leaf(input wire clk);
endmodule
