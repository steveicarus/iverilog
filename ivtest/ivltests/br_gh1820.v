// Check unique, unique0 and priority if statements (IEEE 1800-2017 12.4.2).
// A unique or priority if that has no matching condition and no final
// else reports a warning. Each expected warning is marked below; the
// gold file checks that no other warnings are reported.
module test;
  reg [1:0] sel;
  integer r;
  reg passed = 1'b1;

  task check(input integer got, input integer exp, input integer id);
    if (got !== exp) begin
      $display("FAILED(%0d): got %0d, expected %0d", id, got, exp);
      passed = 1'b0;
    end
  endtask

  initial begin
    // Matching conditions select the expected branch.
    sel = 1; r = -1;
    unique if (sel == 0) r = 0; else if (sel == 1) r = 1; else if (sel == 2) r = 2;
    check(r, 1, 1);
    sel = 2; r = -1;
    unique0 if (sel == 0) r = 0; else if (sel == 2) r = 2;
    check(r, 2, 2);
    sel = 0; r = -1;
    priority if (sel[0] == 0) r = 10; else if (sel[1] == 0) r = 11;
    check(r, 10, 3);

    sel = 3; r = -1;
    unique if (sel == 0) r = 0; else if (sel == 1) r = 1;   // Warning
    check(r, -1, 4);
    priority if (sel == 0) r = 0; else if (sel == 1) r = 1; // Warning
    check(r, -1, 5);
    unique0 if (sel == 0) r = 0; else if (sel == 1) r = 1;
    check(r, -1, 6);

    // An explicit else, even an empty one, is not a violation.
    unique if (sel == 0) r = 0; else r = 9;
    check(r, 9, 7);
    priority if (sel == 0) r = 0; else ;
    check(r, 9, 8);

    // A dangling else belongs to the inner if.
    r = -1;
    unique if (sel == 3) if (sel == 0) r = 1; else r = 2;
    check(r, 2, 9);
    sel = 0; r = -1;
    unique if (sel == 3) if (sel == 0) r = 1; else r = 2;   // Warning
    check(r, -1, 10);

    // An else that is a block is not part of the chain.
    sel = 3; r = -1;
    priority if (sel == 0) r = 0; else begin if (sel == 1) r = 1; end
    check(r, -1, 11);

    // An "else unique if" starts a new chain.
    if (sel == 0) r = 0; else unique if (sel == 1) r = 1;   // Warning
    check(r, -1, 12);

    // Constant conditions.
    unique if (1'b0) r = 5;                                 // Warning
    check(r, -1, 13);
    priority if (1'b1) r = 6;
    check(r, 6, 14);

    if (passed) $display("PASSED");
  end
endmodule
