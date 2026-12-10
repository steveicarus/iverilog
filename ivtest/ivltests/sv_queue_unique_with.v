// Regression: queue unique()/unique_index() with predicate.

module top;

  bit failed = 0;

  `define CHK(cond)     if (!(cond)) begin       $display("FAILED line %0d", `__LINE__);       failed = 1;     end

  int q[$];
  int r[$];

  initial begin
    q = '{4, 7, 2, 5, 7, 1, 6, 3, 1};

    // The with expression is the uniqueness key: item > 2 has the values
    // 1 and 0, so one element per value, first occurrence first.
    r = q.unique() with (item > 2);
    `CHK(r.size == 2);
    `CHK(r[0] == 4);
    `CHK(r[1] == 2);

    r = q.unique_index() with (item > 2);
    `CHK(r.size == 2);
    `CHK(r[0] == 0);
    `CHK(r[1] == 2);

    if (!failed)
      $display("PASSED");
  end
endmodule
