// A whole queue or dynamic array property has no scalar value.

module test;

  class C;
    int q[$];
    int d[];
  endclass

  C c;
  int i;

  initial begin
    c = new;
    if (c.q) i = 1;
    while (c.q) i = 1;
    c.q = {c.q, 2};
    c.d = {c.d, 2};
    case (c.q)
      1: i = 1;
      default: i = 0;
    endcase
  end

endmodule
