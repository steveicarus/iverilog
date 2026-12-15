// Check first(), last(), next() and prev() with an index variable that
// is wider or narrower than the index type (IEEE1800-2017 7.9.8): the
// key is compared at the index width, and a narrower variable gets the
// truncated key and a return value of -1. With no such key, the variable
// is unchanged, also when it is wider (7.9.6).

module test;
  int a[int];
  longint w[longint];
  longint lk;
  int ik;
  byte b;
  int r;
  bit failed = 0;

  task check(input string what, input longint got, input longint exp);
    if (got !== exp) begin
      $display("FAILED: %s: %0d, expected %0d", what, got, exp);
      failed = 1;
    end
  endtask

  initial begin
    a[-5] = 1; a[0] = 2; a[3] = 3; a[300] = 4;

    lk = -3;
    r = a.next(lk);
    check("next(longint) return", r, 1);
    check("next(longint) key", lk, 0);
    lk = 100;
    r = a.prev(lk);
    check("prev(longint) key", lk, 3);
    r = a.first(lk);
    check("first(longint) key", lk, -5);
    lk = 300;
    r = a.next(lk);
    check("next(longint) at end", r, 0);
    check("next(longint) at end key", lk, 300);
    lk = 64'sh1_0000_012c;
    r = a.next(lk);
    check("next(wide longint) at end", r, 0);
    check("next(wide longint) at end key", lk, 64'sh1_0000_012c);

    b = 0;
    r = a.last(b);
    check("last(byte) return", r, -1);
    check("last(byte) key", b, 44);
    r = a.first(b);
    check("first(byte) key", b, -5);

    w[64'sh1_0000_0005] = 1; w[-2] = 2;
    r = w.last(ik);
    check("last(int) return", r, -1);
    check("last(int) key", ik, 5);

    if (!failed) $display("PASSED");
  end
endmodule
