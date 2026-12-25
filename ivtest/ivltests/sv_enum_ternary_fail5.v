// Check that a conditional operator with a 4-state condition cannot be
// assigned to a variable of an enum with a 2-state base type without a
// cast. An ambiguous condition blends the arms, which may not give a valid
// value of the enum.

module test;

  typedef enum bit [1:0] { A, B, C } enum_t;

  enum_t value;
  logic cond;

  initial begin
    value = cond ? A : B; // Error: the result may be blended
    $display("FAILED");
  end

endmodule
