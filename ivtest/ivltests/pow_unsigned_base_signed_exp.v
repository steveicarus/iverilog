// An unsigned base with a signed exponent: the base keeps its unsigned value
// when it is as wide as the expression (IEEE 1800-2023 table 11-4).

module test;

  reg [7:0] b8;
  reg signed [3:0] e;
  reg [7:0] r8;
  reg [15:0] r16;
  wire [7:0] w8 = b8 ** e;
  wire [15:0] w16 = b8 ** e;
  reg failed = 0;

  task check(input [15:0] got, input [15:0] expected, input [8*24:1] msg);
    if (got !== expected) begin
      $display("FAILED: %0s: expected %b got %b", msg, expected, got);
      failed = 1;
    end
  endtask

  initial begin
    // A base greater than 1 with a negative exponent gives 0.
    b8 = 8'hFF; e = -1;
    r8 = b8 ** e; r16 = b8 ** e; #1;
    check(r8, 0, "255 ** -1, 8-bit");
    check(r16, 0, "255 ** -1, 16-bit");
    check(w8, 0, "255 ** -1, 8-bit net");
    check(w16, 0, "255 ** -1, 16-bit net");

    b8 = 8'hFF; e = -2;
    r8 = b8 ** e; #1;
    check(r8, 0, "255 ** -2, 8-bit");
    check(w8, 0, "255 ** -2, 8-bit net");

    b8 = 8'h80; e = -1;
    r8 = b8 ** e; #1;
    check(r8, 0, "128 ** -1, 8-bit");
    check(w8, 0, "128 ** -1, 8-bit net");

    // A base of 1 gives 1, and a base of 0 gives x.
    b8 = 8'h01; e = -1;
    r8 = b8 ** e; #1;
    check(r8, 1, "1 ** -1, 8-bit");
    check(w8, 1, "1 ** -1, 8-bit net");

    b8 = 8'h00; e = -1;
    r8 = b8 ** e; #1;
    check(r8, 8'bx, "0 ** -1, 8-bit");
    check(w8, 8'bx, "0 ** -1, 8-bit net");

    // A non-negative exponent is unchanged.
    b8 = 8'hFF; e = 2;
    r8 = b8 ** e; r16 = b8 ** e; #1;
    check(r8, 8'h01, "255 ** 2, 8-bit");
    check(r16, 16'hFE01, "255 ** 2, 16-bit");
    check(w8, 8'h01, "255 ** 2, 8-bit net");
    check(w16, 16'hFE01, "255 ** 2, 16-bit net");

    b8 = 8'h03; e = 0;
    r8 = b8 ** e; #1;
    check(r8, 1, "3 ** 0, 8-bit");
    check(w8, 1, "3 ** 0, 8-bit net");

    if (!failed) $display("PASSED");
  end

endmodule
