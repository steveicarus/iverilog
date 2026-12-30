// Check the relational operators on constant strings. The strings are
// compared from the first character, and not as numbers.

module test;
  parameter string A = "abc", B = "b", E = "", Q = "a\"";
  localparam bit L1 = A < B, L2 = A > B, L3 = A <= "abc", L4 = B >= "abc", L5 = E < A, L6 = "abcd" > A, L7 = Q < A, L8 = A <= B;
  localparam bit D1 = A == B, D2 = A != B, D3 = A == "abc";
  bit ok = 1;
  `define C(x, v) if ((x) !== v) begin ok = 0; $display("FAILED: %0d", `__LINE__); end
  initial begin

    `C(L1, 1'b1)
    `C(L2, 1'b0)
    `C(L3, 1'b1)
    `C(L4, 1'b1)
    `C(L5, 1'b1)
    `C(L6, 1'b1)
    `C(L7, 1'b1)
    `C(L8, 1'b1)

    `C(D1, 1'b0)
    `C(D2, 1'b1)
    `C(D3, 1'b1)



    if (ok) $display("PASSED");
  end
endmodule
