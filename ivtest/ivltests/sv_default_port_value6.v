// Check that a non-constant default value is rejected for an input port of a
// root module.

reg [7:0] v;

module test(input wire [7:0] i = v);

initial $display("FAILED");

endmodule
