// Check that string variables can still be given values by an initializer
// and by procedural assignment (GitHub issue #2101).
module test;
  string k1 = "abc";
  string k2;
  string sa[2] = '{"ab", "cd"};
  wire [23:0] v = "abc";

  initial k2 = "hello";

  initial begin
    #1;
    if (k1 == "abc" && k1.len() == 3 && k2 == "hello" &&
        sa[0] == "ab" && sa[1] == "cd" && v === 24'h616263)
      $display("PASSED");
    else
      $display("FAILED: k1=%0s k2=%0s sa=%0s,%0s v=%h", k1, k2, sa[0], sa[1], v);
  end
endmodule
