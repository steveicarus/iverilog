// Check that a conditional operator whose condition is a division of 2-state
// operands cannot be assigned to a variable of an enum with a 2-state base
// type without a cast. A division by zero gives x, which blends the arms.

module test;

  typedef enum bit [1:0] { A, B, C } enum_t;

  enum_t value;
  bit [3:0] num;
  bit [3:0] den;

  initial begin
    value = (num / den) ? A : B; // Error: the result may be blended
    $display("FAILED");
  end

endmodule
