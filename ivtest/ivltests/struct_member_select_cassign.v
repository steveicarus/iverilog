// Check continuous assignments to a select of a packed struct or union
// member whose type has more than one packed dimension or a range that
// does not end at 0 (issue #1937).

module test;

  struct packed { logic [1:0][3:0] b; } s1;
  struct packed { logic [10:7] hi; } s2;
  struct packed { logic [3:0] x; logic [0:3] up; } s3;
  struct packed { logic [2:0][1:0][1:0] m; logic [1:0] pad; } s4;
  struct packed { struct packed { logic [5:2] f; } in; logic [1:0] lo; } s5;
  union packed { logic [1:0][3:0] b; logic [7:0] w; } u1;

  logic [3:0] x4;
  logic       d;
  logic [1:0] d2;
  bit failed = 1'b0;

  assign s1.b[1] = x4;          // element 1 of b is s1[7:4]
  assign s2.hi[10] = d;         // bit 10 of hi is s2[3]
  assign s2.hi[8:7] = d2;       // s2[1:0]
  assign s3.up[1:2] = d2;       // up is s3[3:0], up[1] is s3[2], up[2] is s3[1]
  assign s3.x[2 +: 2] = d2;     // s3[7:6]
  assign s4.m[2][0] = d2;       // m[2] is s4[13:10], m[2][0] is s4[11:10]
  assign s4.m[0][1][1] = d;     // s4[5]
  assign s5.in.f[4] = d;        // f is s5[5:2], f[4] is s5[4]
  assign u1.b[0] = x4;          // u1[3:0]

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d). '%s' expected %b, got %b", `__LINE__, \
               `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  // The bits that are not driven must be neither 0 nor 1 (x for a variable,
  // z when the struct becomes a net, for example with -tvlog95).
  `define undriven(val, exp) `check((val) ^ (val), exp)

  initial begin
    x4 = 4'b1011;
    d  = 1'b1;
    d2 = 2'b10;
    #1;
    `check(s1[7:4], 4'b1011)
    `undriven(s1[3:0], 4'bxxxx)
    `check(s2[3], 1'b1)
    `check(s2[1:0], 2'b10)
    `undriven(s2[2], 1'bx)
    `check(s3[7:6], 2'b10)
    `check(s3[2:1], 2'b10)
    `undriven(s3[5:3], 3'bxxx)
    `undriven(s3[0], 1'bx)
    `check(s4[11:10], 2'b10)
    `check(s4[5], 1'b1)
    `undriven(s4[13:12], 2'bxx)
    `undriven(s4[9:6], 4'bxxxx)
    `undriven(s4[4:0], 5'bxxxxx)
    `check(s5[4], 1'b1)
    `undriven(s5[5], 1'bx)
    `undriven(s5[3:0], 4'bxxxx)
    `check(u1[3:0], 4'b1011)
    `undriven(u1[7:4], 4'bxxxx)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
