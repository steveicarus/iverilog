// An unsized signed based literal is a 32-bit signed constant. When it is an
// operand of an unsigned expression it is converted to unsigned and then
// zero-extended, like a sized signed constant (IEEE 1800-2023 11.8.2).
// This is the strict (-gstrict-expr-width) behaviour; in the default lossless
// mode an unsized literal keeps its own signedness.

module test;

  reg [63:0] u, y;
  reg signed [63:0] s, ys;
  reg failed = 0;

  task check(input [63:0] got, input [63:0] expected, input [8*24:1] msg);
    if (got !== expected) begin
      $display("FAILED: %0s: expected %h got %h", msg, expected, got);
      failed = 1;
    end
  endtask

  initial begin
    u = 0;
    s = 0;

    y = 'sh80000001 | u;
    check(y, 64'h0000_0000_8000_0001, "unsized | unsigned");
    y = 32'sh80000001 | u;
    check(y, 64'h0000_0000_8000_0001, "sized | unsigned");
    y = 'sh80000001 + u;
    check(y, 64'h0000_0000_8000_0001, "unsized + unsigned");
    y = 'shFFFFFFFF ^ u;
    check(y, 64'h0000_0000_FFFF_FFFF, "unsized all ones");

    // In a signed expression the literal is still sign-extended.
    ys = 'sh80000001 | s;
    check(ys, 64'hFFFF_FFFF_8000_0001, "unsized | signed");
    y = 'sh80000001;
    check(y, 64'hFFFF_FFFF_8000_0001, "unsized alone");

    // A positive literal is not affected.
    y = 'sh8 | u;
    check(y, 64'h8, "small unsized | unsigned");

    if (!failed) $display("PASSED");
  end

endmodule
