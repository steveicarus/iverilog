// Check that the bits of a bit or part select that are out of bounds, or have
// an undefined index, are 0 for a 2-state vector and X for a 4-state vector.

module test;
  class C;
    bit [7:0]   b;
    logic [7:0] l;
  endclass

  bit [7:0]      b;
  bit [1:8]      r;
  int            n;
  bit [1:0][3:0] m;
  logic [7:0]    l;
  int            a[2];
  C              c;

  // The values have no X bits, but the parameters are 4-state.
  localparam logic [7:0] P = 8'hff;
  localparam logic [15:0] S = "ab";

  integer        idx;

  // The same selects in continuous assignments.
  wire       b_bit   = b[idx];
  wire [3:0] b_up    = b[idx +: 4];
  wire [3:0] b_down  = b[idx -: 4];
  wire       r_bit   = r[idx];
  wire [3:0] m_elem  = m[idx];
  wire       l_bit   = l[idx];
  wire [3:0] l_up    = l[idx +: 4];

  wire       a_bit   = a[1][idx];
  wire       p_bit   = P[idx];

  // Constant selects.
  wire       b_cbit  = b[8];
  wire       b_cundf = b[1'bx];
  wire [3:0] b_chigh = b[9:6];
  wire [3:0] b_clow  = b[1:-2];
  wire [3:0] b_cout  = b[11:8];
  wire [3:0] b_cup   = b[6 +: 4];
  wire [3:0] l_chigh = l[9:6];

  bit            sbit;
  int            sum;
  string         str;
  bit            failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): idx=%0d got %b, expected %b", `__LINE__, idx, \
               val, exp); \
      failed = 1'b1; \
    end

  initial begin
    b = '1; r = '1; n = -1; m = '1; l = '1; a[1] = -1;
    c = new; c.b = '1; c.l = '1;

    // Completely out of bounds, or undefined.
    for (int i = 0; i < 3; i++) begin
      case (i)
        0: idx = 32;
        1: idx = -32;
        2: idx = 'x;
      endcase
      #1;
      `check(b[idx], 1'b0)
      `check(b[idx +: 4], 4'b0000)
      `check(b[idx -: 4], 4'b0000)
      `check(r[idx], 1'b0)
      `check(n[idx], 1'b0)
      `check(m[idx], 4'b0000)
      `check(m[1][idx], 1'b0)
      `check(a[1][idx], 1'b0)
      `check(c.b[idx], 1'b0)
      `check(c.b[idx +: 4], 4'b0000)
      `check(c.l[idx], 1'bx)
      `check(l[idx], 1'bx)
      `check(l[idx +: 4], 4'bxxxx)
      `check(P[idx], 1'bx)
      `check(P[idx +: 4], 4'bxxxx)
      `check(S[idx], 1'bx)
      `check(b_bit, 1'b0)
      `check(b_up, 4'b0000)
      `check(b_down, 4'b0000)
      `check(r_bit, 1'b0)
      `check(m_elem, 4'b0000)
      `check(a_bit, 1'b0)
      `check(l_bit, 1'bx)
      `check(p_bit, 1'bx)
      `check(l_up, 4'bxxxx)

      // System tasks read a select through VPI.
      str = $sformatf("%b %b %0d %h %b", b[idx], b[idx +: 4], n[idx], m[idx],
                      l[idx]);
      `check(str == "0 0000 0 0 x", 1'b1)

      // A 2-state variable must never become X.
      sbit = b[idx];
      `check(sbit, 1'b0)
      sbit = P[idx];
      `check(sbit, 1'b0)
      sum = 5;
      sum += b[idx];
      `check(sum, 5)
      `check(int'(b[idx]), 0)
      if (b[idx] == 0) sum = 1;
      `check(sum, 1)
    end

    // Partially out of bounds.
    idx = 6; #1;
    `check(b[idx +: 4], 4'b0011)
    `check(l[idx +: 4], 4'bxx11)
    `check(b_up, 4'b0011)
    `check(l_up, 4'bxx11)
    idx = 1; #1;
    `check(b[idx -: 4], 4'b1100)
    `check(b_down, 4'b1100)

    // In bounds.
    idx = 3; #1;
    `check(b[idx], 1'b1)
    `check(b[idx +: 4], 4'b1111)
    `check(b_bit, 1'b1)
    `check(b_up, 4'b1111)

    // Constant selects.
    `check(b[8], 1'b0)
    `check(b[-1], 1'b0)
    `check(b[1'bx], 1'b0)
    `check(b[9:6], 4'b0011)
    `check(b[1:-2], 4'b1100)
    `check(b[11:8], 4'b0000)
    `check(b[6 +: 4], 4'b0011)
    `check(b[8 +: 4], 4'b0000)
    `check(b[1'bx +: 4], 4'b0000)
    `check(c.b[8], 1'b0)
    `check(c.b[9:6], 4'b0011)
    `check(c.l[8], 1'bx)
    `check(l[8], 1'bx)
    `check(l[9:6], 4'bxx11)
    str = $sformatf("%b %0d %h %b", b[9:6], b[9:6], a[1][35:28], l[9:6]);
    `check(str == "0011 3 0f xx11", 1'b1)
    `check(b_cbit, 1'b0)
    `check(b_cundf, 1'b0)
    `check(b_chigh, 4'b0011)
    `check(b_clow, 4'b1100)
    `check(b_cout, 4'b0000)
    `check(b_cup, 4'b0011)
    `check(l_chigh, 4'bxx11)

    if (!failed) $display("PASSED");
  end
endmodule
