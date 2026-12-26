// Check the iff qualifier of an event expression (IEEE 1800-2017 9.4.2.3).
// The event only matches when the condition is true at the time of
// the event. An x or z condition does not match.

module test;

  reg clk = 1'b0;
  reg en = 1'b0;
  reg [3:0] sel = 4'b0000;
  reg [7:0] d = 8'd9;
  reg [7:0] q = 8'd0;
  reg flag = 1'b0;
  integer count = 0;
  integer count_any = 0;
  integer t_proc = -1;
  integer t_sel = -1;
  integer t_named = -1;
  integer t_task = -1;
  event ev;
  reg failed = 1'b0;

  always #5 clk = ~clk;

  always @(posedge clk iff en)
    count = count + 1;

  always @(posedge clk)
    count_any = count_any + 1;

  always_ff @(posedge clk iff en)
    q <= d;

  task wait_enabled(output integer t);
    @(posedge clk iff en == 1'b1);
    t = $time;
  endtask

  initial begin
    @(posedge clk iff en);
    t_proc = $time;
  end

  initial begin
    @(posedge clk iff sel);
    t_sel = $time;
  end

  initial begin
    @(ev iff flag) t_named = $time;
  end

  initial begin
    wait_enabled(t_task);
  end

  initial begin
    // Posedges at 5, 15, ..., 55 and negedges at 10, 20, ..., 60.
    #1  -> ev;          // t=1: flag is 0, no match
    #1  sel = 4'b0x00;  // t=2: |sel is x, no match
    #1  flag = 1'b1;    // t=3
    #1  -> ev;          // t=4: match
    #8  en = 1'bx;      // t=12: no match at 15 or 20
        d = 8'd1;
    #5  sel = 4'b0100;  // t=17
    #5  en = 1'b1;      // t=22: match at 25, 30 and 35
        d = 8'd2;
    #20 en = 1'b0;      // t=42: no match at 45 or 55
        d = 8'd3;
    #20 ;               // t=62

    if (count !== 2 || count_any !== 6) begin
      $display("FAILED: count = %0d, count_any = %0d", count, count_any);
      failed = 1'b1;
    end
    if (q !== 8'd2) begin
      $display("FAILED: q = %0d", q);
      failed = 1'b1;
    end
    if (t_proc !== 25 || t_task !== 25) begin
      $display("FAILED: t_proc = %0d, t_task = %0d", t_proc, t_task);
      failed = 1'b1;
    end
    if (t_sel !== 25) begin
      $display("FAILED: t_sel = %0d", t_sel);
      failed = 1'b1;
    end
    if (t_named !== 4) begin
      $display("FAILED: t_named = %0d", t_named);
      failed = 1'b1;
    end

    if (!failed)
      $display("PASSED");
    $finish;
  end

endmodule
