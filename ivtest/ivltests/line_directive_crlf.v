// Check that `line and `pragma directives are accepted when the source
// file uses DOS (CRLF) line endings. This file must be checked out with
// CRLF line endings (see ivtest/.gitattributes).
module test;

  reg failed = 0;

`pragma protect begin
`pragma protect end

  initial begin
`line 100 "renamed.v" 0
    if (`__LINE__ !== 100) begin
      $display("FAILED: line %0d, expected 100", `__LINE__);
      failed = 1;
    end
    if (`__FILE__ != "renamed.v") begin
      $display("FAILED: file %s, expected renamed.v", `__FILE__);
      failed = 1;
    end
    if (!failed) $display("PASSED");
  end

endmodule
