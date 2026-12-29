module test;
  reg clk, en, rst, d, q;
  reg failed;

  always @(posedge clk or posedge rst)
    if (rst) q <= 0;
    else if (en) q <= d;

  (* ivl_synthesis_off *)
  initial begin
    failed = 0;
    en = 1;
    d = 1;
    rst = 0;
    clk = 0;
    #1 clk = 1;
    #1 en = 0;
    d = 0;
    #1 clk = 0;
    #1 clk = 1;
    #1 clk = 0;
    #1 if (q !== 1) begin
      $display("FAILED: disabled clock, q = %b", q);
      failed = 1;
    end

    en = 1;
    #1 clk = 1;
    #1 if (q !== 0) begin
      $display("FAILED: first edge after enable, q = %b", q);
      failed = 1;
    end

    rst = 1;
    d = 1;
    #1 clk = 0;
    #1 rst = 0;
    #1 clk = 1;
    #1 if (q !== 1) begin
      $display("FAILED: first edge after reset, q = %b", q);
      failed = 1;
    end
    if (!failed) $display("PASSED");
  end
endmodule
