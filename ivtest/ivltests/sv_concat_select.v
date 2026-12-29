// Check that a select of a concatenation or a multiple concatenation
// (IEEE 1800-2017 11.4.12, A.8.4) is elaborated correctly.

module test;

  reg failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %b, got %b", `__LINE__, \
               `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  localparam [7:0] P = {4'h3, 4'hc}[5:2];

  logic [3:0] a = 4'ha;
  logic [3:0] b = 4'h5;
  logic [2:0] c = 3'b110;
  integer i;
  logic [7:0] r;

  // Reference values, extended with 'x above the concatenation width.
  logic [15:0] ref_ab = {8'bx, 8'ha5};
  logic [15:0] ref_bc = {9'bx, 7'b0101110};
  logic [15:0] ref_ca = {9'bx, 7'b1101010};

  wire [3:0] w = {a, b}[6:3];
  wire wb = {b, c}[i];

  logic [3:0] comb;
  always_comb comb = {c, a}[i +: 4];

  initial begin
    `check(P, 8'b00001111);
    `check({a, b}[5:2], 4'b1001);
    `check({a, b}[7], 1'b1);
    `check({a, b}[7 -: 4], 4'ha);
    `check({a, {b, a}[3:0]}, 8'haa);
    `check({2{a}}[6:1], 6'b010101);
    `check({a, b, c}[0 +: 3], c);
    r = {a, b}[5:2];
    `check(r, 8'b00001001);
    // The result of a select is unsigned.
    `check($signed(4'sd0) + {4'sb1111, 4'sb1111}[3:0], 15);

    for (i = 0; i < 8; i = i + 1) begin
      #1;
      `check({a, b}[i], ref_ab[i]);
      `check({a, b}[i +: 2], ref_ab[i +: 2]);
      `check({a, b}[i + 1 -: 2], ref_ab[i +: 2]);
      `check(w, 4'b0100);
      `check(wb, ref_bc[i]);
      `check(comb, ref_ca[i +: 4]);
    end

    // Out-of-range and undefined indices read as 'x.
    i = 8;
    `check({a, b}[i], 1'bx);
    `check({a, b}[i - 1 +: 2], 2'bx1);
    i = 'x;
    `check({a, b}[i], 1'bx);
    `check({a, b}[9:8], 2'bxx);

    if (!failed) $display("PASSED");
  end

endmodule
