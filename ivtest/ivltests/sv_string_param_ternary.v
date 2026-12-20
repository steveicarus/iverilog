// Check that a string parameter can be given the value of a conditional
// expression with string literal arms.
module test;
  parameter bit SEL = 0;
  localparam string C1 = 1 ? "yes" : "no";
  localparam string C2 = SEL ? "yes" : "no";
  localparam string C3 = C2 == "no" ? {C1, "!"} : "";

  initial begin
    if (C1 == "yes" && C1.len() == 3 && C2 == "no" && C2.len() == 2 &&
        C3 == "yes!" && C3.len() == 4)
      $display("PASSED");
    else
      $display("FAILED: C1=%0s/%0d C2=%0s/%0d C3=%0s/%0d",
               C1, C1.len(), C2, C2.len(), C3, C3.len());
  end
endmodule
