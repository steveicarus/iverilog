// A bit index after the unpacked indices selects within a single element.
module test;
  localparam logic [7:0] A [0:1] = '{8'ha7, 8'h80};
  localparam logic [0:7] ASC [0:1] = '{8'h40, 8'h02};
  localparam logic [7:4] NZ [1:0] = '{4'h4, 4'h2};
  localparam logic [7:0] T [0:1][0:1] = '{'{8'h02, 8'h04},
                                         '{8'h08, 8'h10}};
  localparam bit [7:0] B [0:1] = '{8'ha7, 8'h80};
  localparam bit S [2][3] = '{ '{1'b0, 1'b1, 1'b0},
                                '{1'b1, 1'b1, 1'b0} };
  localparam logic [1:0][7:0] P = 16'h80a7;
  localparam logic K = A[0][1];
  localparam logic [3:0] HI = A[0][7:4];

  integer i, j, k;
  logic [7:0] N [0:1];
  logic [7:0] built;
  reg [63:0] text;
  reg failed;
  wire ca;
  logic comb;

  assign ca = A[0][i];
  always_comb comb = A[0][i];

  function automatic logic get_bit(input integer idx);
    get_bit = A[0][idx];
  endfunction

  `define check(val, exp) \
    if (val !== exp) begin \
      $display("FAILED(%0d). '%s' expected %h, got %h", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end

  initial begin
    failed = 1'b0;
    N[0] = 8'ha7;
    i = 1;
    j = 1;
    #1;
    `check(K, 1'b1);
    `check(A[0][1], 1'b1);
    `check(A[0][i], 1'b1);
    `check(A[1][7], 1'b1);
    `check(A[i][1], 1'b0);
    `check(A[i][j], 1'b0);
    `check(ca, 1'b1);
    `check(comb, 1'b1);
    `check(get_bit(i), 1'b1);
    `check($bits(A[0][1]), 1);
    `check($bits(A[0][i]), 1);
    $sformat(text, "%b", A[0][1]);
    `check(text, "1");
    $sformat(text, "%b", A[i][j]);
    `check(text, "0");

    `check(ASC[0][1], 1'b1);
    `check(ASC[0][i], 1'b1);
    `check(NZ[0][5], 1'b1);
    `check(T[0][0][1], 1'b1);
    `check(T[0][0][i], 1'b1);
    `check(T[i][0][3], 1'b1);
    `check(T[0][i][2], 1'b1);
    k = 4;
    `check(T[i][j][k], 1'b1);

    // Scalar-element arrays: both indices select unpacked elements.
    `check(S[0][1], 1'b1);
    `check(S[1][0], 1'b1);
    `check(S[i][j], 1'b1);
    `check(S[0][0], 1'b0);

    // Whole elements, part selects, ordinary arrays and packed parameters.
    `check(A[i], 8'h80);
    `check($bits(A[0]), 8);
    `check(N[0][i], A[0][i]);
    `check(P[0][i], 1'b1);
    `check(P[0][1], 1'b1);
    i = 0;
    `check(A[i][j], 1'b1);
    j = 4;
    `check(HI, 4'ha);
    `check(A[0][7:4], 4'ha);
    `check(A[0][j +: 4], 4'ha);
    `check(A[0][7 -: 4], 4'ha);
    j = 5;
    `check(NZ[i][j], 1'b1);
    for (k = 0; k < 8; k = k + 1)
      built[k] = A[0][k];
    `check(built, A[0]);

    // Neither end of an element may spill into its neighbor.
    `check(A[0][8], 1'bx);
    `check(A[0][-1], 1'bx);
    `check(A[1][-1], 1'bx);
    `check(A[0][1'bx], 1'bx);
    `check(A[0][1'bz], 1'bx);
    `check(B[0][8], 1'b0);
    j = 8;
    `check(A[i][j], 1'bx);
    `check(B[0][j], 1'b0);
    i = 1;
    j = -1;
    `check(A[i][j], 1'bx);
    j = 'bx;
    `check(A[0][j], 1'bx);
    i = 3;
    #1;
    `check(ca, 1'b0);
    `check(comb, 1'b0);
    if (!failed) $display("PASSED");
  end
endmodule
