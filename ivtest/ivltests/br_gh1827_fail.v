// GitHub issue #1827: Check that an error is reported when the package does not
// have a variable with the name, even when the module has one.

package pkg;
  int x;
endpackage

module source (
  output int value
);
  assign value = 1;
endmodule

module test;

  int a;
  int b;
  int c;
  int d;

  assign pkg::a = 1;
  source i_b (.value(pkg::b));

  initial begin
    pkg::c = 1;
    for (pkg::d = 0; pkg::x < 2; pkg::x++) begin
    end
  end

endmodule
