// Check that the values an expression passes through while its operands
// settle do not cancel the pending event of a delayed continuous assignment.
module test;

  reg failed = 0;

  // The expression from issue #2099.
  reg [1:0]  rs1 = 2'd2;
  reg [30:0] rs4 = 31'd1;
  wire y;
  assign #2 y = 1'b1 >> (rs1[1:0] ~^ $signed(rs1[rs4 % 2]));

  // The same process changes the operand twice before the assignment is
  // evaluated.
  reg a = 1'b1;
  wire b;
  assign #2 b = a;

  // The same for a net with strengths, and for a real net.
  wire s;
  assign (strong0, weak1) #2 s = a;
  wire real r;
  assign #2 r = a ? 1.5 : 0.5;

  // The operand really changes twice, so the first event is cancelled.
  reg c = 1'b1;
  wire d;
  assign #2 d = c;

  // The pulse is the final value, so the pending event is cancelled.
  reg e = 1'b1;
  wire f;
  assign #2 f = e;

  task check(input exp_new, input exp_d);
    begin
      if (y !== exp_new || b !== exp_new || s !== exp_new ||
          r != (exp_new ? 1.5 : 0.5)) begin
        $display("FAILED: t=%0t y=%b b=%b s=%b r=%f, expected %b",
                 $time, y, b, s, r, exp_new);
        failed = 1;
      end
      if (d !== exp_d) begin
        $display("FAILED: t=%0t d=%b, expected %b", $time, d, exp_d);
        failed = 1;
      end
      if (f !== 1'b1) begin
        $display("FAILED: t=%0t f=%b, expected 1", $time, f);
        failed = 1;
      end
    end
  endtask

  always @(posedge c) if ($time == 11) c <= 1'b0;

  initial begin
    #10;
    rs4 <= 31'd0;
    a = 1'b0;
    c = 1'b0;
    e = 1'b0;
    #1;                 // t=11
    check(1'b1, 1'b1);
    rs1 <= 2'd3;
    a = 1'b1;
    a = 1'b0;
    c <= 1'b1;
    e = 1'b1;
    #1;                 // t=12, sample after the events of this time step
    #0 #0 check(1'b0, 1'b1);
    #1;                 // t=13
    #0 #0 check(1'b0, 1'b0);
    #5 check(1'b0, 1'b0);
    if (!failed) $display("PASSED");
  end

endmodule
