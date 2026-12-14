// Order real and string elements by a with expression.

module test;

  class C;
    real rq[$];
    string sq[$];
    static real srq[$];
    static string ssq[$];
  endclass

  C c;
  real rq[$];
  real rd[];
  string sq[$];
  string sd[];
  int iq[$];
  bit failed = 0;

  `define CHK(cond) \
    if ((cond) !== 1'b1) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  initial begin
    rq.sort with (item);
    sq.rsort with (item);
    `CHK(rq.size() == 0 && sq.size() == 0);

    rq = '{3.5, 1.25, 2.0};
    rq.sort with (item);
    `CHK(rq[0] == 1.25 && rq[1] == 2.0 && rq[2] == 3.5);
    rq.rsort with (item);
    `CHK(rq[0] == 3.5 && rq[1] == 2.0 && rq[2] == 1.25);

    sq = '{"pear", "apple", "orange"};
    sq.sort with (item);
    `CHK(sq[0] == "apple" && sq[1] == "orange" && sq[2] == "pear");
    sq.rsort with (item);
    `CHK(sq[0] == "pear" && sq[1] == "orange" && sq[2] == "apple");

    iq = '{4, 1, 2};
    iq.sort with (1.0 / item);
    `CHK(iq[0] == 4 && iq[1] == 2 && iq[2] == 1);

    sq = '{"bbb", "a", "cc"};
    sq.sort with (item.len());
    `CHK(sq[0] == "a" && sq[1] == "cc" && sq[2] == "bbb");

    rq = '{2.9, 1.1, 3.5};
    rq.sort with ($rtoi(item));
    `CHK(rq[0] == 1.1 && rq[1] == 2.9 && rq[2] == 3.5);

    rd = new[3];
    rd[0] = 3.5; rd[1] = 1.25; rd[2] = 2.0;
    rd.sort with (item);
    `CHK(rd[0] == 1.25 && rd[1] == 2.0 && rd[2] == 3.5);

    sd = new[3];
    sd[0] = "pear"; sd[1] = "apple"; sd[2] = "orange";
    sd.rsort with (item);
    `CHK(sd[0] == "pear" && sd[1] == "orange" && sd[2] == "apple");

    rq = '{3.5, 1.25, 2.0};
    rq.sort(x) with (x);
    `CHK(rq[0] == 1.25 && rq[1] == 2.0 && rq[2] == 3.5);

    c = new;
    c.rq = '{2.5, 0.5};
    c.rq.sort with (item);
    `CHK(c.rq[0] == 0.5 && c.rq[1] == 2.5);
    c.sq = '{"b", "a"};
    c.sq.rsort with (item);
    `CHK(c.sq[0] == "b" && c.sq[1] == "a");

    C::srq = '{2.5, 0.5};
    C::srq.sort with (item);
    `CHK(C::srq[0] == 0.5 && C::srq[1] == 2.5);
    C::ssq = '{"b", "a"};
    C::ssq.sort with (item);
    `CHK(C::ssq[0] == "a" && C::ssq[1] == "b");

    if (!failed)
      $display("PASSED");
  end

endmodule
