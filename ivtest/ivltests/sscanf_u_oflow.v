/*
 * Regression test for a heap buffer overflow in the %u format code of
 * $sscanf(). A match width close to the maximum unsigned value made the
 * word count (width+31)/32 wrap to zero, so the trailing width mask
 * accessed val_ptr[words-1], an index that underflowed to a huge value
 * far past the allocation. The width now spans more words than fit, so
 * the match reaches end of input without changing the destination.
 */
module top;
  reg [63:0] str;
  reg [31:0] in, out;
  integer res;

  initial begin
    // To avoid embedded NULL bytes each byte must have a 1.
    in = 32'b000x100z_001z000x_101xxxzz_100z111x;
    out = 32'hdeadbeef;
    $sformat(str, "%u%u", in, in);
    res = $sscanf(str, "%4294967294u", out);
    if (res !== -1) $display("FAILED: $sscanf() returned %d", res);
    else if (out !== 32'hdeadbeef) $display("FAILED: out changed to %h", out);
    else $display("PASSED");
  end
endmodule
