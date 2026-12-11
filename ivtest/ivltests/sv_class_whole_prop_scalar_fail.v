// A whole queue or dynamic array property has no scalar value.

module test;

  class C;
    int q[$];
    int d[];
  endclass

  C c;

  initial begin
    c = new;
    if (c.q) c.q.delete();
    while (c.q) c.q.delete();
    repeat (c.q) c.q.delete();
    case (c.q)
      1: c.q.delete();
      default: ;
    endcase
  end

endmodule
