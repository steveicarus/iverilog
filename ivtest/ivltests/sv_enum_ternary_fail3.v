// Check that a conditional operator whose arms are of an enum type other
// than the target type cannot be assigned to an enum variable.

module test;

  typedef enum logic [1:0] { A, B, C } enum1_t;
  typedef enum logic [1:0] { X, Y, Z } enum2_t;

  enum1_t value;
  logic cond;

  initial begin
    value = cond ? X : Y; // Error: enum2_t is not compatible with enum1_t
    $display("FAILED");
  end

endmodule
