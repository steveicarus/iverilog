// GitHub issue #1170: The sizer target reported an error for the scope of the
// compilation unit ($unit), and for the scopes of packages, so it failed for
// every design when a SystemVerilog generation was selected.

package pkg;
  localparam WIDTH = 4;
  typedef logic [WIDTH-1:0] data_t;
endpackage

typedef logic flag_t;

module child(
  input  pkg::data_t a,
  input  pkg::data_t b,
  output pkg::data_t sum
);
  assign sum = a + b;
endmodule

module test(
  input  pkg::data_t a,
  input  pkg::data_t b,
  output pkg::data_t sum,
  output flag_t      zero
);
  child dut(.a(a), .b(b), .sum(sum));
  assign zero = ~|sum;
endmodule
