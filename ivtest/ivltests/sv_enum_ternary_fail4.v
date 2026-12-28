// Check that a nested conditional operator with an integer literal arm
// cannot be assigned to an enum net without a cast.

module test;

  typedef enum logic [1:0] { A, B, C } enum_t;

  enum_t value;
  logic cond1;
  logic cond2;

  assign value = cond1 ? A : (cond2 ? B : 2); // Error: requires a cast

  initial begin
    $display("FAILED");
  end

endmodule
