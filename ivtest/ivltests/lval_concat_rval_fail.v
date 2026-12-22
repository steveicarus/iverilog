// Check that an undeclared name in the r-value of a blocking assignment to an
// l-value concatenation is reported as an error.

module test;
  reg cout;
  reg [3:0] s, a;

  initial begin
    {cout, s} = a + b; // Error: b is not declared.
    {cout, s[3:2], s[1:0]} = #1 b; // Error: b is not declared.
    $display("FAILED");
  end
endmodule
