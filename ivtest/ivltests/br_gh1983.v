// Check that a constant index outside the range of an inner packed
// dimension selects nothing: a read gives x and a write is ignored, even
// though the flattened bit position falls inside the vector (issue #1983).

module test;

logic [1:0][3:0]      m, w;
logic [0:1][0:3]      q, qw;
logic [2:0][1:0][3:0] c, cw;
logic [1:0][3:0]      a [2];
logic [1:0][0:0]      s;
logic [1:0][3:0]      nb;
localparam int K = 4;

reg failed = 0;

task check(input [31:0] got, input [31:0] exp, input [8*24-1:0] what);
  if (got !== exp) begin
    $display("FAILED: %0s = %b, expected %b", what, got, exp);
    failed = 1;
  end
endtask

initial begin
  m = 8'b0001_0000;     // only m[1][0] is 1
  q = 8'b0000_1000;     // only q[1][0] is 1
  c = '1;
  a[1] = 8'h10;         // only a[1][1][0] is 1

  // Reads
  check(m[0][4],    1'bx, "m[0][4]");
  check(m[0][-1],   1'bx, "m[0][-1]");
  check(m[1][4],    1'bx, "m[1][4]");
  check(m[2][-1],   1'bx, "m[2][-1]");
  check(m[0][K],    1'bx, "m[0][K]");
  check(m[1][0],    1'b1, "m[1][0]");
  check(m[0][3],    1'b0, "m[0][3]");
  check(q[0][4],    1'bx, "q[0][4]");
  check(q[1][-1],   1'bx, "q[1][-1]");
  check(c[0][2][0], 1'bx, "c[0][2][0]");
  check(c[0][1][4], 1'bx, "c[0][1][4]");
  check(c[2][1][3], 1'b1, "c[2][1][3]");
  check(a[1][0][4], 1'bx, "a[1][0][4]");
  check(a[1][1][0], 1'b1, "a[1][1][0]");

  // Writes
  w = '0;
  w[0][5] = 1'b1;
  w[1][-1] = 1'b1;
  w[0][K] = 1'b1;
  w[1][3] = 1'b1;
  check(w, 8'b1000_0000, "w");

  qw = '0;
  qw[0][4] = 1'b1;
  qw[1][1] = 1'b1;
  check(qw, 8'b0000_0100, "qw");

  cw = '0;
  cw[0][2][0] = 1'b1;
  cw[1][0][4] = 1'b1;
  check(cw, 24'd0, "cw");

  s = '0;
  s[0][1] = 1'b1;
  check(s, 2'b00, "s");

  nb = '0;
  nb[0][4] <= 1'b1;
  #1 check(nb, 8'd0, "nb");

  if (!failed)
    $display("PASSED");
end

endmodule
