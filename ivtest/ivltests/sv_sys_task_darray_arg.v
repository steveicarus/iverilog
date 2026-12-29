// Regression: a queue or dynamic array value that is not a variable
// (the result of a locator method or of a function) can be passed to a
// system task.

module top;

  bit failed = 0;

  `define CHK(got, exp) \
    if ((got) != (exp)) begin \
      $display("FAILED line %0d: got \"%s\", expected \"%s\"", \
               `__LINE__, got, exp); \
      failed = 1; \
    end

  typedef int iq_t[$];

  int q[$] = '{3, 1, 4, 1, 5};
  int d[] = '{9, 2, 6, 2};
  int e[$];
  iq_t r;
  string got, exp;

  function automatic iq_t squares(int n);
    iq_t res;
    for (int i = 0; i < n; i++)
      res.push_back(i * i);
    return res;
  endfunction

  task automatic check_local(int n);
    int lq[$];
    lq = '{n, n + 1, n - 5};
    $sformat(got, "%p", lq.min());
    `CHK(got, "'{5}");
  endtask

  class C;
    int cq[$] = '{8, 4, 8};
    function void check();
      $sformat(got, "%p %p", cq.unique(), cq.max());
      `CHK(got, "'{8, 4} '{8}");
    endfunction
  endclass

  C c;

  initial begin
    $sformat(got, "%p", q.min());
    `CHK(got, "'{1}");

    $sformat(got, "%p", d.unique());
    `CHK(got, "'{9, 2, 6}");

    $sformat(got, "%p", squares(4));
    `CHK(got, "'{0, 1, 4, 9}");

    $sformat(got, "%p %p %0d %p", q.max(), d.unique_index(), 7, squares(2));
    `CHK(got, "'{5} '{0, 1, 2} 7 '{0, 1}");

    // The result must print the same as the value in a variable.
    r = e.min();
    $sformat(exp, "%p", r);
    $sformat(got, "%p", e.min());
    `CHK(got, exp);

    check_local(10);

    c = new;
    c.check();

    if (!failed)
      $display("PASSED");
  end
endmodule
