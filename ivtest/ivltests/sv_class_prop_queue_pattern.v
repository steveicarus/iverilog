// Assignment patterns for real and string queue class properties.

module test;

  class C;
    real r[$];
    string s[$];
    real br[$:2];
    real d[];
    string ds[];
    static real sr[$];
  endclass

  C c;
  bit failed = 0;

  `define CHK(cond) \
    if (!(cond)) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  initial begin
    c = new;

    c.r = '{1.5, 2.5, 3.5};
    `CHK(c.r.size() == 3);
    `CHK(c.r[0] == 1.5 && c.r[1] == 2.5 && c.r[2] == 3.5);

    c.s = '{"a", "bb", "ccc"};
    `CHK(c.s.size() == 3);
    `CHK(c.s[0] == "a" && c.s[1] == "bb" && c.s[2] == "ccc");

    // A bounded queue keeps only the elements that fit.
    c.br = '{1.0, 2.0, 3.0, 4.0};
    `CHK(c.br.size() == 3);
    `CHK(c.br[0] == 1.0 && c.br[2] == 3.0);

    // Dynamic arrays already worked and are checked as a control.
    c.d = '{7.5, 8.5};
    `CHK(c.d.size() == 2 && c.d[1] == 8.5);
    c.ds = '{"x", "y"};
    `CHK(c.ds.size() == 2 && c.ds[1] == "y");

    // Static properties are nets and also worked before.
    C::sr = '{9.5, 8.5};
    `CHK(C::sr.size() == 2 && C::sr[0] == 9.5);

    // An empty pattern clears the queue.
    c.r = '{};
    `CHK(c.r.size() == 0);
    c.s = '{};
    `CHK(c.s.size() == 0);

    if (!failed)
      $display("PASSED");
  end
endmodule
