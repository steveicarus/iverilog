// Check that $value$plusargs with %b, %o or %h handles a value that has
// no digit, and that a trailing "_" does not stop the scan outside the
// string.

module test;

  reg [7:0] b, o, h, s;
  integer rc;
  reg failed;

  initial begin
    failed = 1'b0;
    b = 8'd0;
    o = 8'd0;
    h = 8'd0;
    s = 8'd0;

    if (!$value$plusargs("b=%b", b) || b !== 8'bx) begin
      $display("FAILED: b = %b", b);
      failed = 1'b1;
    end

    if (!$value$plusargs("o=%o", o) || o !== 8'bx) begin
      $display("FAILED: o = %b", o);
      failed = 1'b1;
    end

    if (!$value$plusargs("h=%h", h) || h !== 8'bx) begin
      $display("FAILED: h = %b", h);
      failed = 1'b1;
    end

    rc = $sscanf("1_", "%b", s);
    if (rc !== 1 || s !== 8'd1) begin
      $display("FAILED: rc = %0d, s = %b", rc, s);
      failed = 1'b1;
    end

    if (!failed) $display("PASSED");
  end

endmodule
