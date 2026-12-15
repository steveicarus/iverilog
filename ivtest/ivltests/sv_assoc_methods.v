// Check the associative array methods num(), size(), exists(), delete(),
// first(), last(), next() and prev() (IEEE 1800-2017 7.9), and foreach
// over an associative array (12.7.3): keys are visited in index order.

module test;

  bit failed = 1'b0;

  `define check(val, exp) do \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d). expected %0h, got %0h", `__LINE__, \
               (exp), (val)); \
      failed = 1'b1; \
    end \
  while (0)

  `define check_s(val, exp) do \
    if ((val) != (exp)) begin \
      $display("FAILED(%0d). expected %s, got %s", `__LINE__, \
               (exp), (val)); \
      failed = 1'b1; \
    end \
  while (0)

  int by_name[string];
  logic [7:0] by_int[int];
  shortint by_short[shortint];
  string k, order;
  int i, r, sum;

  initial begin
    // String keys sort lexicographically (7.8.2).
    by_name["pear"] = 3;
    by_name["apple"] = 1;
    by_name["fig"] = 2;
    by_name["apples"] = 4;

    `check(by_name.exists("fig"), 1);
    `check(by_name.exists("figs"), 0);

    r = by_name.first(k);
    `check(r, 1);
    `check_s(k, "apple");
    r = by_name.next(k);
    `check(r, 1);
    `check_s(k, "apples");
    r = by_name.last(k);
    `check(r, 1);
    `check_s(k, "pear");
    r = by_name.next(k);
    `check(r, 0);
    `check_s(k, "pear");
    r = by_name.prev(k);
    `check(r, 1);
    `check_s(k, "fig");
    // next() and prev() of a key that is not in the array
    k = "b";
    r = by_name.next(k);
    `check(r, 1);
    `check_s(k, "fig");
    k = "b";
    r = by_name.prev(k);
    `check(r, 1);
    `check_s(k, "apples");

    order = "";
    foreach (by_name[key]) order = {order, key, ";"};
    `check_s(order, "apple;apples;fig;pear;");

    by_name.delete("apples");
    by_name.delete("none");
    `check(by_name.num(), 3);
    `check(by_name.exists("apples"), 0);
    by_name.delete();
    `check(by_name.num(), 0);
    r = by_name.first(k);
    `check(r, 0);

    // Signed integral keys sort numerically (7.8.4).
    by_int[100] = 8'd1;
    by_int[-7] = 8'd2;
    by_int[0] = 8'd3;
    by_int[-100] = 8'd4;
    r = by_int.first(i);
    `check(i, -100);
    r = by_int.next(i);
    `check(i, -7);
    r = by_int.last(i);
    `check(i, 100);
    i = 50;
    r = by_int.prev(i);
    `check(r, 1);
    `check(i, 0);

    sum = 0;
    order = "";
    foreach (by_int[key]) begin
      sum = sum * 10 + by_int[key];
      order = {order, $sformatf("%0d;", key)};
    end
    `check(sum, 4231);
    `check_s(order, "-100;-7;0;100;");

    // A walk with first()/next() in a loop.
    by_short[-2] = 20;
    by_short[7] = 70;
    by_short[3] = 30;
    sum = 0;
    begin
      shortint sk;
      r = by_short.first(sk);
      while (r) begin
        sum = sum + by_short[sk];
        r = by_short.next(sk);
      end
      `check(sk, 7);
    end
    `check(sum, 120);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
