// Comparing whole unpacked arrays is not supported yet.

module test;

  class C;
    int q[$];
  endclass

  int q1[$];
  int q2[$];
  int d1[];
  int d2[];
  C c1;
  C c2;

  initial begin
    q1 = '{1, 2};
    q2 = '{1, 2};
    d1 = new[2];
    d2 = new[2];
    c1 = new;
    c2 = new;
    c1.q = '{1, 2};
    c2.q = '{1, 2};

    if (q1 == q2)
      $display("EQ");
    if (q1 === q2)
      $display("SEQ");
    if (d1 == d2)
      $display("DEQ");
    if (c1.q == c2.q)
      $display("PEQ");
  end

endmodule
