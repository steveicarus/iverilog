// Check that a conditional operator whose arms are of different enum types
// cannot be assigned to an enum variable without a cast.

module test;

  typedef enum logic [1:0] { A, B, C } enum1_t;
  typedef enum logic [1:0] { X, Y, Z } enum2_t;

  enum1_t value;
  logic cond;

  initial begin
    value = cond ? A : Y; // Error: arms of different enum types
    $display("FAILED");
  end

endmodule
