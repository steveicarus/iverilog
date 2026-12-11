// Elements of a container property are scalars even though the whole
// property is not.

module test;

  class C;
    int q[$];
    int d[];
  endclass

  C c;
  bit failed = 0;
  int n = 0;

  `define CHK(cond) \
    if (!(cond)) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  initial begin
    c = new;
    c.q = '{1, 0};
    c.d = new[2];
    c.d[0] = 0;
    c.d[1] = 1;

    if (c.q[0]) ;
    else failed = 1;

    `CHK((c.q[1] ? 1 : 0) == 0);

    case (c.q[0])
      1: ;
      default: failed = 1;
    endcase

    repeat (c.q[0]) n += 1;
    `CHK(n == 1);
    `CHK(c.d[0] == 0 && c.d[1] == 1);

    if (!failed)
      $display("PASSED");
  end

endmodule
