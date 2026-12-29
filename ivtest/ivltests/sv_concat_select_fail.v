// Check that invalid selects of a concatenation are reported.

module test;

  logic [3:0] a, b;
  integer i;
  logic [7:0] r;
  string s;

  initial begin
    r = {a, b}[2:5];      // Reversed part-select
    r = {a, b}[i:0];      // Non-constant part-select bounds
    r = {a, b}[i +: i];   // Non-constant indexed part-select width
    r = {a, b}[0 +: 0];   // Zero indexed part-select width
    r = {s, "x"}[1];      // String concatenation
  end

endmodule
