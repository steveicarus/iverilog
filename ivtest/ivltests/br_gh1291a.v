// Check that a module with an always @* block can be instantiated both with
// one signal on several ports and with different signals. This used to fail
// an assertion in the compiler (issue #1291).

module pass(output reg out, input wire in, input wire ctrl);
  always @* begin
    if (ctrl === 1'b1) begin
      out <= in;
    end
  end
endmodule

module test;

  reg a, c;
  wire b, d;

  pass p1 (b, a, c);
  pass p2 (d, a, a);

  reg failed = 1'b0;

  initial begin
    a = 1'b1;
    c = 1'b0;
    #1;
    if (b !== 1'bx || d !== 1'b1) begin
      $display("FAILED: b = %b, d = %b, expected x 1", b, d);
      failed = 1'b1;
    end

    c = 1'b1;
    #1;
    if (b !== 1'b1 || d !== 1'b1) begin
      $display("FAILED: b = %b, d = %b, expected 1 1", b, d);
      failed = 1'b1;
    end

    if (!failed)
      $display("PASSED");
  end

endmodule
