module test;
  logic [3:3] lone;
  logic [0:0] zero_label;
  logic [3:2] descending;
  logic [2:3] ascending;
  integer i, j;

  initial begin
    lone = 1'b1;
    zero_label = 1'b1;
    descending = 2'b10;
    ascending = 2'b10;
    i = 3;
    j = 2;
    if (lone[i -: 2] !== 2'b1x || lone[j +: 2] !== 2'b1x)
      $fatal(1, "Variable-base reference checks failed");
    if (descending[3 -: 2] !== 2'b10 || ascending[2 +: 2] !== 2'b10
        || lone[3 +: 1] !== 1'b1 || lone[5 +: 2] !== 2'bxx)
      $fatal(1, "An existing direction, width or bounds control changed");
    if (lone[3 -: 2] !== 2'b1x || lone[2 +: 2] !== 2'b1x
        || zero_label[0 -: 2] !== 2'b1x)
      $fatal(1, "One-bit vector read lost its in-range bit: -: %b +: %b",
             lone[3 -: 2], lone[2 +: 2]);
    lone = 1'b0;
    lone[3 -: 2] = 2'b10;
    if (lone !== 1'b1)
      $fatal(1, "Constant -: write did not preserve the in-range bit");
    lone = 1'b0;
    lone[2 +: 2] = 2'b10;
    if (lone !== 1'b1)
      $fatal(1, "Constant +: write did not preserve the in-range bit");
    lone = 1'b0;
    lone[i -: 2] = 2'b10;
    if (lone !== 1'b1)
      $fatal(1, "Variable-base write control changed");
    lone[5 +: 2] = 2'b00;
    if (lone !== 1'b1)
      $fatal(1, "An entirely out-of-range write altered the vector");
    $display("PASSED");
  end
endmodule
