// A whole unpacked array is not a scalar operand.

module test;

  class C;
    int q[$];
  endclass

  C c;
  int q[$];
  int x;

  initial begin
    c = new;
    q = '{1, 2};
    c.q = '{1, 2};

    x = q + 1;
    x = q * 2;
    x = q >> 1;
    x = q && 1;
    x = q[q];

    x = c.q + 1;
    x = c.q * 2;
    x = c.q >> 1;
    x = c.q && 1;
    x = c.q[c.q];

    if (!q) x = 1;
    if (-q) x = 1;
    $display("%b", |q);
    case (!q)
      1'b1: x = 1;
    endcase
    if (!c.q) x = 1;
  end

endmodule
