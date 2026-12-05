// sum()/product() with a `with` clause on real queues and dynamic arrays.

module test;

  class C;
    real q[$];
    real d[];
  endclass

  C c;
  real q[$];
  real d[];
  real eq[$];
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

    if (!failed)
      $display("PASSED");
  end
endmodule
