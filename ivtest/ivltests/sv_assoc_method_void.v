// The associative array methods can be called as statements, with or
// without a void cast (IEEE1800-2017 7.9, 13.4.1). first(), last(),
// next() and prev() still update the key variable.

module test;
  int a[int];
  string s[string];
  int k;
  string sk;
  bit failed = 0;

  initial begin
    a[5] = 50;
    a[-2] = 20;
    a[9] = 90;
    s["b"] = "B";
    s["a"] = "A";

    void'(a.num());
    void'(a.size());
    void'(a.exists(5));
    void'(a.first(k));
    if (k != -2) failed = 1;
    void'(a.next(k));
    if (k != 5) failed = 1;
    void'(a.last(k));
    if (k != 9) failed = 1;
    void'(a.prev(k));
    if (k != 5) failed = 1;
    a.first(k);
    if (k != -2) failed = 1;
    void'(s.last(sk));
    if (sk != "b") failed = 1;
    s.prev(sk);
    if (sk != "a") failed = 1;
    // No next key: the key variable is unchanged.
    k = 9;
    void'(a.next(k));
    if (k != 9) failed = 1;
    if (a.num() != 3 || s.num() != 2) failed = 1;

    if (failed)
      $display("FAILED");
    else
      $display("PASSED");
  end
endmodule
