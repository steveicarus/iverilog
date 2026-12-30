// Check the value of, and the warnings for, constant part selects of the
// elements of packed arrays that are out of range of the vector. Printing
// the declared range in the warning used to abort the compiler.

module test;

  logic [1:0][7:0] a;
  logic [0:1][1:4] b;
  logic [2:1][0:1][3:0] c;
  logic [1:0][7:0] m [0:1];
  logic [7:0] v;

  reg failed;

  task check(input [5:0] val, input [5:0] exp);
    if (val !== exp) begin
      $display("FAILED: expected %b, got %b", exp, val);
      failed = 1'b1;
    end
  endtask

  initial begin
    failed = 1'b0;

    a = 16'habcd;
    b = 8'h9c;
    c = 16'h1234;
    m[1] = 16'h5678;
    v = 8'ha5;

    // After the vector
    check(a[1][9:4], 6'bxx1010);
    check(b[0][-1:4], 6'bxx1001);
    check(c[2][0][5:0], 6'bxx0001);
    check(m[1][1][9:4], 6'bxx0101);
    check(v[9:4], 6'bxx1010);

    // Before the vector
    check(a[0][3:-2], 6'b1101xx);
    check(b[1][1:6], 6'b1100xx);
    check(c[1][1][3:-2], 6'b0100xx);
    check(m[1][0][3:-2], 6'b1000xx);
    check(v[3:-2], 6'b0101xx);

    // Not in the vector at all
    check(a[2][5:0], 6'bxxxxxx);
    check(m[0][-1][5:0], 6'bxxxxxx);

    if (!failed)
      $display("PASSED");
  end

endmodule
