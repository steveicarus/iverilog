// Check the operator assignments involving enumerations that remain
// legal: integral targets, explicit selects of an enumeration variable,
// and explicit casts.

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if (val !== exp) begin \
      $display("FAILED(%0d). '%s' expected %0d, got %0d", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end

  typedef enum logic [1:0] { A, B, C, D } e_t;

  e_t val;
  int i;
  logic [1:0] v;

  initial begin
    val = B;
    i = 1;
    i += val;
    `check(i, 2);
    i <<= val;
    `check(i, 4);
    v = 2'd0;
    v |= C;
    `check(v, 2);

    val[1:0] += 1;
    `check(val, C);
    val[0] ^= 1'b1;
    `check(val, D);

    val = A;
    val = e_t'(val + 2);
    `check(val, C);
    for (val = A; val != D; val = val.next()) i++;
    `check(i, 7);

    if (!failed) $display("PASSED");
  end

endmodule
