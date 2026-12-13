// Order the original elements by the value and signedness of the with expression.

module test;

  class C;
    int q[$];
    int d[];
    static int sq[$];
    static int sd[];
  endclass

  C c;
  int unsigned q[$];
  int d[];
  int index = -1;
  bit failed = 0;

  `define CHK(cond) \
    if ((cond) !== 1'b1) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  initial begin
    q.sort() with (item + 1);
    d.rsort() with (-item);
    `CHK(q.size() == 0 && d.size() == 0);

    // The signed four-bit keys are 2, -1, -8 and 2.
    q = '{2, 15, 8, 2};
    q.sort(index) with ($signed(index[3:0]));
    `CHK(q.size() == 4 && q[0] == 8 && q[1] == 15 && q[2] == 2 && q[3] == 2);
    q.rsort() with ($signed(item[3:0]));
    `CHK(q[0] == 2 && q[1] == 2 && q[2] == 15 && q[3] == 8);

    // A part select is unsigned even when the element is signed.
    d = '{3, -7, 4};
    d.rsort with (item[3:0]);
    `CHK(d[0] == -7 && d[1] == 4 && d[2] == 3);
    d.sort() with (item[3:0]);
    `CHK(d[0] == 3 && d[1] == 4 && d[2] == -7);

    c = new;
    c.q = '{2, 7};
    c.q.sort with (item * index);
    `CHK(c.q[0] == 7 && c.q[1] == 2);
    c.d = '{7, 2};
    c.d.rsort(x) with (-x);
    `CHK(c.d[0] == 2 && c.d[1] == 7);

    C::sq = '{7, 2};
    C::sq.rsort() with (-item);
    `CHK(C::sq[0] == 2 && C::sq[1] == 7);
    C::sd = new[2];
    C::sd[0] = 2;
    C::sd[1] = 7;
    C::sd.sort() with (-item);
    `CHK(C::sd[0] == 7 && C::sd[1] == 2);

    if (!failed)
      $display("PASSED");
  end
endmodule
