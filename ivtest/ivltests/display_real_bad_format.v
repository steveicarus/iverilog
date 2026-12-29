// Check that $display() reports an incompatible value for the format codes
// that a real value cannot be delivered in, instead of reading the member of
// the s_vpi_value union that was never written.
//
// The leading %c matters: it leaves the integer argument in the low half of
// the union, so the pointer that the following format code would read is
// built from that value, which turns the bad read into a fault.
//
// %o is supported for a real, so it is checked here against %h and %b.

module top;

  integer pad;
  real rv;

  initial begin
    pad = 32'h11112261;
    rv = 1.5;

    $display("%c%s", pad, rv);
    $display("%c%u", pad, rv);
    $display("%c%z", pad, rv);
    $display("%c%v", pad, rv);

    rv = 2748.0;
    $display("%o %h %b", rv, rv, rv);

    rv = -2.0;
    $display("%o %h %b", rv, rv, rv);

    $display("PASSED");
  end

endmodule
