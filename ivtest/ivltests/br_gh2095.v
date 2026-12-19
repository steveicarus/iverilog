// Check that reading a string variable in a continuous assignment gives a
// compile error instead of a compiler assertion, a vvp internal error, or a
// wrong value (GitHub issue #2095).
module test;
  string s = "hello";
  string s2 = "world";

  function automatic int f(string x);
    return x.len();
  endfunction

  wire [31:0] k1 = s.len();
  wire [31:0] k3 = $size(s);
  wire        k4 = (s == "hello");
  wire        k5 = (s < s2);
  wire [7:0]  k6 = s[0];
  wire [7:0]  k7 = s[1];
  wire [31:0] k8 = f(s);
  string      k9;
  assign k9 = s;

  initial $display("FAILED: this should not compile");
endmodule
