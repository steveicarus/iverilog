// Check that the array query functions use the declared dimensions of a
// parameter.

package pkg;
  localparam logic [15:8] PP = 8'h5;
endpackage

module sub #(
  parameter logic [7:4] P[3:1] = '{4'd1, 4'd2, 4'd3}
);
  localparam SIZE = $size(P);
  localparam WIDTH = $size(P, 2);
endmodule

module test;

  typedef struct packed {
    logic [3:0] a;
    logic [2:0] b;
  } pair_t;

  localparam logic [15:8] V = 8'h5;
  localparam logic [0:7] R = 8'h5;
  localparam [11:4] E = 8'h5;
  localparam logic [1:0][11:4] D = 16'h5;
  localparam int A[3] = '{1, 2, 3};
  localparam logic [3:0] M[2][5:1] = '{default: '{default: 4'd1}};
  localparam pair_t S[2] = '{'{4'd1, 3'd2}, '{4'd3, 3'd4}};
  localparam bit B = 1'b1;
  localparam U = 5;
  localparam signed I = 5;
  localparam W = 12'd5;

  sub #(.P('{4'd4, 4'd5, 4'd6})) dut();

  // The result is a constant.
  localparam N = $size(A);
  logic [N-1:0] vec;

  reg failed;

  `define check(val, exp) \
    if (val !== exp) begin \
      $display("FAILED(%0d): '%s' expected %0d, got %0d", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end

  `define check_dim(name, dim, l, r, lo, hi, inc, sz) \
    `check($left(name, dim), l) \
    `check($right(name, dim), r) \
    `check($low(name, dim), lo) \
    `check($high(name, dim), hi) \
    `check($increment(name, dim), inc) \
    `check($size(name, dim), sz)

  `define check_dims(name, dims, unpacked) \
    `check($dimensions(name), dims) \
    `check($unpacked_dimensions(name), unpacked)

  initial begin
    failed = 1'b0;

    `check_dim(V, 1, 15, 8, 8, 15, 1, 8)
    `check_dims(V, 1, 0)
    `check_dim(R, 1, 0, 7, 0, 7, -1, 8)
    `check_dim(E, 1, 11, 4, 4, 11, 1, 8)
    `check_dim(pkg::PP, 1, 15, 8, 8, 15, 1, 8)

    `check_dim(D, 1, 1, 0, 0, 1, 1, 2)
    `check_dim(D, 2, 11, 4, 4, 11, 1, 8)
    `check_dims(D, 2, 0)

    `check_dim(A, 1, 0, 2, 0, 2, -1, 3)
    `check_dim(A, 2, 31, 0, 0, 31, 1, 32)
    `check_dims(A, 2, 1)

    `check_dim(M, 1, 0, 1, 0, 1, -1, 2)
    `check_dim(M, 2, 5, 1, 1, 5, 1, 5)
    `check_dim(M, 3, 3, 0, 0, 3, 1, 4)
    `check_dims(M, 3, 2)

    `check_dim(S, 1, 0, 1, 0, 1, -1, 2)
    `check_dim(S, 2, 6, 0, 0, 6, 1, 7)
    `check_dims(S, 2, 1)

    // Without a declared range the width comes from the value.
    `check_dim(U, 1, 31, 0, 0, 31, 1, 32)
    `check_dims(U, 1, 0)
    `check_dim(I, 1, 31, 0, 0, 31, 1, 32)
    `check_dims(I, 1, 0)
    `check_dim(W, 1, 11, 0, 0, 11, 1, 12)
    `check_dims(W, 1, 0)
    `check_dims(B, 0, 0)

    // These dimensions do not exist.
    `check($size(V, 2), 32'bx)
    `check($left(M, 4), 32'bx)

    `check($bits(vec), 3)
    `check(dut.SIZE, 3)
    `check(dut.WIDTH, 4)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
