// The paths to two differently parameterized instances both print as
// tb.a.b. Their generated module names must also avoid real definitions.
module probe #(parameter MODE = 0) (output Q);
  assign Q = MODE;
endmodule

module branch(output Q);
  probe #(.MODE(0)) b(Q);
endmodule

module \probe[tb.a.b] (output Q);
  assign Q = 1'b1;
endmodule

module \probe[tb.a.b]$1 (output Q);
  assign Q = 1'b0;
endmodule

module tb;
  wire nested, literal, original, alternate;
  integer failed;

  branch a(nested);
  probe #(.MODE(1)) \a.b (literal);
  \probe[tb.a.b] c(original);
  \probe[tb.a.b]$1 d(alternate);

  initial begin
    failed = 0;
    #1;
    if ({nested, literal} !== 2'b01) begin
      $display("Expected nested/literal 01, got %b%b", nested, literal);
      failed = 1;
    end
    if ({original, alternate} !== 2'b10) begin
      $display("Expected original/alternate 10, got %b%b", original, alternate);
      failed = 1;
    end
    if (!failed) $display("PASSED");
  end
endmodule
