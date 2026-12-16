// Check every element type of an associative array when entries are
// deleted and new ones are added in their place: a new entry starts at
// the default value of its type (IEEE1800-2017 7.8.6), not at the value
// of a deleted entry. Also check a copy of an array after deletes.

module test;
  class item;
    int v;
    function new(int x);
      v = x;
    endfunction
  endclass

  logic [99:0] w[int];
  bit [7:0] b[int];
  byte sb[string];
  real r[int];
  string s[int];
  item o[string];
  item h;
  int c[int];
  int d[int];
  int k;
  bit failed = 0;

  initial begin
    w[1] = 100'h1; w[2] = 100'h2; w[3] = 100'h3;
    b[1] = 8'h11; b[2] = 8'h22; b[3] = 8'h33;
    sb["x"] = -1; sb["y"] = -2;
    r[1] = 1.5; r[2] = 2.5; r[3] = 3.5;
    s[1] = "one"; s[2] = "two"; s[3] = "three";
    o["p"] = new(1); o["q"] = new(2);

    w.delete(2);
    b.delete(2);
    sb.delete("y");
    r.delete(2);
    s.delete(2);
    o.delete("q");

    // New entries made by a read-modify-write start at the default.
    w[4] += 1;
    b[4] += 1;
    sb["z"] += 1;
    r[4] += 0.25;
    s[4] = "four";
    o["r"] = new(3);

    if (w.num() != 3 || w.exists(2) || $isunknown(w[4]) !== 1'b1) failed = 1;
    if (w[1] !== 100'h1 || w[3] !== 100'h3) failed = 1;
    if (b.num() != 3 || b.exists(2) || b[4] !== 8'h01 || b[3] !== 8'h33) failed = 1;
    if (sb.num() != 2 || sb.exists("y") || sb["z"] !== 1 || sb["x"] !== -1) failed = 1;
    if (r.num() != 3 || r.exists(2) || r[4] != 0.25 || r[3] != 3.5) failed = 1;
    if (s.num() != 3 || s.exists(2) || s[4] != "four" || s[1] != "one") failed = 1;
    if (o.num() != 2 || o.exists("q")) failed = 1;
    h = o["r"];
    if (h == null || h.v != 3) failed = 1;
    h = o["p"];
    if (h == null || h.v != 1) failed = 1;

    // Delete all, then refill.
    for (k = 0; k < 8; k++) c[k] = k * 10;
    for (k = 0; k < 8; k += 2) c.delete(k);
    for (k = 10; k < 14; k++) c[k] += k;
    k = 0;
    foreach (c[i]) begin
      if (c[i] != (i < 10 ? i * 10 : i)) failed = 1;
      k++;
    end
    if (k != 8) failed = 1;

    // A copy keeps the keys and values and is walked in key order.
    d = c;
    c.delete(1);
    c[1] += 5;
    if (d.num() != 8 || d[1] != 10 || c[1] != 5) failed = 1;
    if (d.first(k) != 1 || k != 1) failed = 1;
    if (d.next(k) != 1 || k != 3) failed = 1;
    if (d.last(k) != 1 || k != 13) failed = 1;
    d.delete(13);
    if (d.last(k) != 1 || k != 12 || d.num() != 7) failed = 1;
    if (c.num() != 8 || !c.exists(13)) failed = 1;

    w.delete();
    if (w.num() != 0 || w.first(k) != 0) failed = 1;
    w[7] = 100'h7;
    if (w.num() != 1 || w[7] !== 100'h7) failed = 1;

    if (failed)
      $display("FAILED");
    else
      $display("PASSED");
  end
endmodule
