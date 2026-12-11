// Check that it is an error to assign a streaming concatenation to a target
// that has fewer bits than the stream. This is an example from IEEE 1800-2017
// section 11.4.14.

module test;

  int a, b, c;
  int j;

  initial begin
    j = {>>{a, b, c}}; // Error: j is 32 bits, the stream is 96 bits
    $display("FAILED");
  end

endmodule
