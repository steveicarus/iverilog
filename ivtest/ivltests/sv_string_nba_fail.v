// Nonblocking assignments to an element of a string array, and to a character
// of a string, are not supported. Check that there is an error message.

module test;
  string sa[2], s;
  initial begin
    sa[1] <= "x";
    s[1] <= "x";
    $display("FAILED");
  end
endmodule
