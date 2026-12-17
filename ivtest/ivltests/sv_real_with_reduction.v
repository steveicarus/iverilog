// Real-valued sum() and product() with a `with` clause.

module test;

  class C;
    real q[$];
    real d[];
    int counts[$];
    int samples[];
  endclass

  C c;
  real q[$];
  real d[];
  real eq[$];
  int counts[$];
  logic signed [7:0] samples[];
  real s;
  real p;
  integer failed = 0;

  task check(input real got, input real expected, input string msg);
    if (got != expected) begin
      $display("FAILED: %s expected %f got %f", msg, expected, got);
      failed = 1;
    end
  endtask

  initial begin
    q.push_back(1.0);
    q.push_back(2.0);
    q.push_back(3.0);
    d = new[3];
    d[0] = 2.0;
    d[1] = 3.0;
    d[2] = 4.0;

    c = new;
    c.q.push_back(1.0);
    c.q.push_back(2.0);
    c.q.push_back(3.0);
    c.d = new[3];
    c.d[0] = 2.0;
    c.d[1] = 3.0;
    c.d[2] = 4.0;

    s = q.sum() with (item > 1.0);
    check(s, 2.0, "local queue sum predicate");
    s = q.sum() with (item);
    check(s, 6.0, "local queue sum value");
    p = q.product() with (item > 1.0);
    check(p, 0.0, "local queue product predicate");
    s = q.sum() with (item + index);
    check(s, 9.0, "local queue sum item+index");

    p = d.product() with (item > 2.0);
    check(p, 0.0, "local darray product predicate");
    s = d.sum() with (item * 2.0);
    check(s, 18.0, "local darray sum value");

    s = c.q.sum() with (item > 1.0);
    check(s, 2.0, "prop queue sum predicate");
    p = c.d.product() with (item >= 3.0);
    check(p, 0.0, "prop darray product predicate");

    s = eq.sum() with (item > 1.0);
    p = eq.product() with (item > 1.0);
    check(s, 0.0, "empty queue sum");
    check(p, 1.0, "empty queue product");

    check(counts.sum() with (item * 0.25), 0.0, "empty integer queue sum");
    counts = '{1, 3};
    samples = new[2];
    samples[0] = -1;
    samples[1] = 3;
    c.counts = counts;
    c.samples = new[1];
    c.samples[0] = 1;

    check(counts.sum() with (item * 0.5), 2.0, "integer queue sum");
    check(samples.product() with (item * 0.5), -0.75, "signed array product");
    check(c.counts.product() with (item * 0.5), 0.75, "property queue product");
    check(c.samples.sum() with (item * 0.25), 0.25, "property array sum");

    if (!failed)
      $display("PASSED");
  end
endmodule
