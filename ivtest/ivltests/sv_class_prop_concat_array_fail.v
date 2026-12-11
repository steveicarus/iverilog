// An unpacked array cannot be an item of a queue concatenation yet.

module test;

  class C;
    int q[$];
    int d[];
  endclass

  C c;

  initial begin
    c = new;
    c.q = {c.q, 1};
    c.d = {c.d, 1};
  end

endmodule
