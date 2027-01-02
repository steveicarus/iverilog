// GitHub issue #2245: Check that a member of a packed array of structs can be
// written if the packed array is an element of an unpacked array. The leading
// indices select the element of the unpacked array, and only the remaining
// indices select the struct in the packed array.

module drive(output logic [7:0] q);
  assign q = 8'hc3;
endmodule

module test;

  typedef struct packed {
    logic [7:0] h;
    logic [7:0] f;
  } pair_t;

  typedef struct packed {
    pair_t [1:0] p;
    logic [7:0]  t;
  } nest_t;

  pair_t [1:0]      a[2];
  pair_t [2:1][0:2] b[3:2][-1:1];
  nest_t [0:1]      c[1:2];
  pair_t [1:0]      d[2];
  wire pair_t [1:0] w[2];

  int i, j;
  bit failed = 1'b0;

`define check(val, exp) \
  if ((val) !== (exp)) begin \
    $display("FAILED(%0d). '%s' expected %h, got %h", `__LINE__, \
	     `"val`", (exp), (val)); \
    failed = 1'b1; \
  end

  // Continuous assignments to a variable and to a net
  assign d[0] = 32'h00000000;
  assign d[1][0] = 16'h5678;
  assign d[1][1].h = 8'h12;
  assign d[1][1].f = 8'h5a;

  assign w[0] = 32'h01020304;
  assign w[1][0].h = 8'h56;
  assign w[1][0].f[7:4] = 4'h7;
  assign w[1][0].f[3:0] = 4'h8;
  assign w[1][1].h = 8'h12;
  drive u_drive(w[1][1].f);

  initial begin
    a[0] = 32'h00000000;
    a[1] = 32'h12345678;
    a[1][1].f = 8'h5a;
    `check(a[0], 32'h00000000)
    `check(a[1], 32'h125a5678)
    `check(a[1][1].f, 8'h5a)

    // The index of the unpacked array can be a variable
    i = 0;
    a[i][1].h = 8'hc3;
    i = 1;
    a[i][0].f = 8'ha5;
    `check(a[0], 32'hc3000000)
    `check(a[1], 32'h125a56a5)
    `check(a[i][0].f, 8'ha5)

    // An element that does not exist is not written
    i = 2;
    a[i][0].f = 8'hff;
    `check(a[0], 32'hc3000000)
    `check(a[1], 32'h125a56a5)

    // Selects of the member
    a[1][0].h[7:4] = 4'h9;
    a[1][0].h[0] = 1'b1;
    a[1][1].h[2+:3] = 3'b111;
    `check(a[1], 32'h1e5a97a5)

    // Nonblocking and compound assignments
    i = 1;
    a[1][1].f <= 8'h11;
    a[i][0].f <= 8'h22;
    #1;
    `check(a[1], 32'h1e119722)
    a[1][1].f += 8'h22;
    a[i][0].h ^= 8'hff;
    `check(a[1], 32'h1e336822)
    `check(a[0], 32'hc3000000)

    // Several dimensions, with ranges in both directions
    foreach (b[m,n]) b[m][n] = '0;
    i = 2;
    j = 1;
    b[3][-1][2][0].f = 8'h11;
    b[i][j][1][2].h = 8'h22;
    b[2][0][1][0].f = 8'h33;
    `check(b[3][-1], 96'h0011_0000_0000_0000_0000_0000)
    `check(b[3][0],  96'h0)
    `check(b[3][1],  96'h0)
    `check(b[2][-1], 96'h0)
    `check(b[2][0],  96'h0000_0000_0000_0033_0000_0000)
    `check(b[2][1],  96'h0000_0000_0000_0000_0000_2200)
    `check(b[i][j][1][2].h, 8'h22)

    // Nested members
    c[1] = '0;
    c[2] = '0;
    c[1][0].p[1].f = 8'h11;
    c[2][1].p[0].h = 8'h22;
    c[2][0].t = 8'h33;
    `check(c[1], 80'h0011000000_0000000000)
    `check(c[2], 80'h0000000033_0000220000)

    `check(d[0], 32'h00000000)
    `check(d[1], 32'h125a5678)
    `check(w[0], 32'h01020304)
    `check(w[1], 32'h12c35678)

    force w[1][1].f = 8'h99;
    #1;
    `check(w[0], 32'h01020304)
    `check(w[1], 32'h12995678)
    release w[1][1].f;
    #1;
    `check(w[1], 32'h12c35678)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
