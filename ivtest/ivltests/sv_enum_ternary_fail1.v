// Check that a conditional operator with an integer literal arm cannot be
// assigned to an enum variable without a cast.

module test;

  typedef enum logic [1:0] { A, B, C } enum_t;

  enum_t value;
  logic cond;

  initial begin
    value = cond ? A : 1; // Error: requires a cast
    $display("FAILED");
  end

endmodule
