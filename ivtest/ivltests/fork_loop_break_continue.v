// Check that break and continue work in a loop that is inside of a branch of
// a fork, also when loops and forks are nested.

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if (val !== exp) begin \
      $display("FAILED(%0d): '%s' expected %0d, got %0d", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end

  // Skip 2, stop at 4. The sum is 1 + 3 = 4.
  `define body(n, sum) \
    begin \
      #1 n = n + 1; \
      if (n == 2) continue; \
      if (n == 4) break; \
      sum = sum + n; \
    end

  int a[6];
  int d[];
  int q[string];
  int n[8], sum[8];
  int outer, inner, after;

  initial begin
    d = new[6];
    q["a"] = 1; q["b"] = 2; q["c"] = 3; q["d"] = 4; q["e"] = 5;
    for (int i = 0; i < 8; i = i + 1) begin
      n[i] = 0;
      sum[i] = 0;
    end

    // One kind of loop in each branch.
    fork
      for (int i = 0; i < 6; i = i + 1) `body(n[0], sum[0])
      forever `body(n[1], sum[1])
      repeat (6) `body(n[2], sum[2])
      while (n[3] < 6) `body(n[3], sum[3])
      do `body(n[4], sum[4]) while (n[4] < 6);
      foreach (a[i]) `body(n[5], sum[5])
      foreach (d[i]) `body(n[6], sum[6])
      foreach (q[i]) `body(n[7], sum[7])
    join
    for (int i = 0; i < 8; i = i + 1) begin
      `check(n[i], 4);
      `check(sum[i], 4);
    end

    // A loop with a fork that has a loop in its branch. The break and
    // continue after the inner fork belong to the outer loop.
    outer = 0;
    inner = 0;
    after = 0;
    fork
      begin
        repeat (5) begin
          outer = outer + 1;
          fork
            repeat (5) begin
              #1 inner = inner + 1;
              if (inner % 3 == 0) break;
            end
            #1;
          join
          if (outer == 1) continue;
          if (outer == 3) break;
          after = after + 1;
        end
        after = after + 10;
      end
      #1;
    join
    `check(outer, 3);
    `check(inner, 9);
    `check(after, 11);

    // The same with one branch, join_any and join_none.
    outer = 0;
    inner = 0;
    forever begin
      outer = outer + 1;
      fork
        forever begin
          #1 inner = inner + 1;
          if (inner % 2 == 1) continue;
          break;
        end
      join_any
      fork
        repeat (3) begin
          inner = inner + 10;
          break;
        end
      join_none
      #1;
      if (outer < 3) continue;
      break;
    end
    `check(outer, 3);
    `check(inner, 36);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
