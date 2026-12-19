// Check that a string variable can still be used in an event control and
// in procedural code, which do not go through net synthesis (GitHub issue
// #2095).
module test;
  string s = "hello";
  int events = 0;
  int waits = 0;
  logic [31:0] len;

  always @(s) events++;

  always_comb len = s.len();

  initial begin
    wait (s == "hi");
    waits++;
  end

  initial begin
    #1 s = "hi";
    #1 s = "world";
    #1;
    if (events === 2 && waits === 1 && len === 5)
      $display("PASSED");
    else
      $display("FAILED: events=%0d waits=%0d len=%0d", events, waits, len);
  end
endmodule
