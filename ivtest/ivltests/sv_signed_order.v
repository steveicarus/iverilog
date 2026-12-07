// Signed element ordering for queue/darray sort(), rsort(), min() and max().

module test;

  class C;
    int q[$];
    int d[];
  endclass

  C c;
  int q[$];
  int d[];
  int r[$];
  byte bq[$];
  byte br[$];
  longint lq[$];
  longint lr[$];
  logic signed [7:0] sq[$];
  logic signed [7:0] sr[$];
  logic [7:0] uq[$];
  logic [7:0] ur[$];
  integer failed = 0;

  task check(input integer got, input integer expected, input string msg);
    if (got !== expected) begin
      $display("FAILED: %s expected %0d got %0d", msg, expected, got);
      failed = 1;
    end
  endtask

  initial begin
    q = '{-5, 3, -1, 0};
    q.sort();
    check(q[0], -5, "queue sort 0");
    check(q[1], -1, "queue sort 1");
    check(q[2], 0, "queue sort 2");
    check(q[3], 3, "queue sort 3");
    q.rsort();
    check(q[0], 3, "queue rsort 0");
    check(q[3], -5, "queue rsort 3");
    r = q.min(); check(r[0], -5, "queue min");
    r = q.max(); check(r[0], 3, "queue max");
    r = q.min() with (item); check(r[0], -5, "queue min with");
    r = q.max() with (item); check(r[0], 3, "queue max with");

    d = new[4];
    d[0] = -5; d[1] = 3; d[2] = -1; d[3] = 0;
    d.sort();
    check(d[0], -5, "darray sort 0");
    check(d[3], 3, "darray sort 3");
    r = d.min(); check(r[0], -5, "darray min");
    r = d.max(); check(r[0], 3, "darray max");

    c = new;
    c.q = '{-5, 3, -1, 0};
    c.q.sort();
    check(c.q[0], -5, "prop queue sort 0");
    check(c.q[3], 3, "prop queue sort 3");
    r = c.q.min(); check(r[0], -5, "prop queue min");
    r = c.q.max() with (item); check(r[0], 3, "prop queue max with");

    c.d = new[4];
    c.d[0] = -5; c.d[1] = 3; c.d[2] = -1; c.d[3] = 0;
    c.d.sort();
    check(c.d[0], -5, "prop darray sort 0");
    check(c.d[3], 3, "prop darray sort 3");
    r = c.d.max(); check(r[0], 3, "prop darray max");

    bq = '{-8'sd5, 8'sd3, -8'sd1};
    bq.sort();
    check(bq[0], -5, "byte queue sort 0");
    check(bq[2], 3, "byte queue sort 2");
    br = bq.min(); check(br[0], -5, "byte queue min");

    lq = '{-64'sd5, 64'sd3, -64'sd1};
    lq.sort();
    check(lq[0], -5, "longint queue sort 0");
    check(lq[2], 3, "longint queue sort 2");
    lr = lq.min(); check(lr[0], -5, "longint queue min");

    sq = '{-8'sd5, 8'sd3, -8'sd1};
    sq.sort();
    check(sq[0], -5, "logic signed queue sort 0");
    check(sq[2], 3, "logic signed queue sort 2");
    sr = sq.max(); check(sr[0], 3, "logic signed queue max");

    uq = '{8'h80, 8'h01, 8'hff};
    uq.sort();
    check(uq[0], 1, "unsigned queue sort 0");
    check(uq[1], 128, "unsigned queue sort 1");
    check(uq[2], 255, "unsigned queue sort 2");
    ur = uq.min(); check(ur[0], 1, "unsigned queue min");

    if (!failed) $display("PASSED");
  end
endmodule
