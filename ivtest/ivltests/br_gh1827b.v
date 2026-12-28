// GitHub issue #1827: Check that a continuous assignment and an output port
// drive the variable of the package, and not a variable of the module that has
// the same name.

package pkg;
  logic [7:0] a;
  logic [7:0] b;
  logic [7:0] c;
  logic [7:0] d;
  logic [7:0] e;
endpackage

module source (
  output logic [7:0] value
);
  assign value = 8'haa;
endmodule

module test;

  bit failed = 1'b0;

  logic [7:0] a;
  logic [7:0] b;
  logic [7:0] c;
  logic [7:0] in = 8'h31;

`define check(val, exp) do \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d). '%s' expected %h, got %h", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end \
  while (0)

  assign pkg::a = in;
  assign {pkg::b[3:0], pkg::b[7:4]} = in;
  source i_c (.value(pkg::c));
  source i_d (.value(pkg::d));
  always_comb pkg::e = in + 8'h01;

  initial begin
    #1;
    `check(pkg::a, 8'h31);
    `check(pkg::b, 8'h13);
    `check(pkg::c, 8'haa);
    `check(pkg::d, 8'haa);
    `check(pkg::e, 8'h32);

    in = 8'h42;
    #1;
    `check(pkg::a, 8'h42);
    `check(pkg::b, 8'h24);
    `check(pkg::e, 8'h43);

    `check(a, 8'hxx);
    `check(b, 8'hxx);
    `check(c, 8'hxx);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
