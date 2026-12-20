// Check that a continuous assignment to a string variable gives a compile
// error instead of a 1-bit net or a vvp assertion (GitHub issue #2101).
module test;
  string k1, k2, k3, k4, k5;
  string sa[2];
  wire [23:0] v = "abc";

  assign k1 = "abc";
  assign k2 = {"a", "bc"};
  assign k3 = 1'b1 ? "a" : "b";
  assign k4 = v;
  assign #1 k5 = "abc";
  assign sa = '{"ab", "cd"};

  initial $display("FAILED: this should not compile");
endmodule
