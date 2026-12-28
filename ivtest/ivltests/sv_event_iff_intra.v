// Check the iff qualifier of an event expression (IEEE 1800-2017 9.4.2.3)
// in an intra-assignment event control. The right-hand side is evaluated
// before the wait.

module test;

  reg clk = 1'b0;
  reg en = 1'b0;
  reg [7:0] d = 8'd9;
  reg [7:0] v = 8'd0;
  reg [7:0] w = 8'd0;
  integer t_v = -1;
  integer t_w = -1;
  reg failed = 1'b0;

  always #5 clk = ~clk;

  initial begin
    v = @(negedge clk iff en) d;
    t_v = $time;
  end

  initial begin
    w = repeat (2) @(posedge clk iff en) d;
    t_w = $time;
  end

  initial begin
    // Posedges at 5, 15, ..., 45 and negedges at 10, 20, ..., 50.
    #12 en = 1'bx;      // t=12: no match at 15 or 20
        d = 8'd1;
    #10 en = 1'b1;      // t=22: match at 25, 30 and 35
        d = 8'd2;
    #20 en = 1'b0;      // t=42: no match at 45 or 50
    #10 ;               // t=52

    if (v !== 8'd9 || t_v !== 30) begin
      $display("FAILED: v = %0d, t_v = %0d", v, t_v);
      failed = 1'b1;
    end
    if (w !== 8'd9 || t_w !== 35) begin
      $display("FAILED: w = %0d, t_w = %0d", w, t_w);
      failed = 1'b1;
    end

    if (!failed)
      $display("PASSED");
    $finish;
  end

endmodule
