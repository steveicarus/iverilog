// A continuous assignment to a bit of a packed array, with a constant index
// outside the range of the inner dimension, is an error rather than a drive
// of the neighbouring element (issue #1983).

module test;

wire [1:0][3:0] w;

assign w[0][5] = 1'b1;

initial $display("FAILED");

endmodule
