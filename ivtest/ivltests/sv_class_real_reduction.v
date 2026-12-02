// sum()/product() on real queue and dynamic-array class properties.

module test;

  class C;
    real q[$];
    real d[];
  endclass

  C c;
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
    c = new;
    c.q.delete();
    c.d = new[0];

    s = c.q.sum();
    p = c.q.product();
    check(s, 0.0, "empty queue sum");
    check(p, 1.0, "empty queue product");

    s = c.d.sum();
    p = c.d.product();
    check(s, 0.0, "empty darray sum");
    check(p, 1.0, "empty darray product");

    c.q.push_back(1.5);
    c.q.push_back(2.0);
    c.q.push_back(3.5);
    c.d = new[3];
    c.d[0] = 1.5;
    c.d[1] = 2.0;
    c.d[2] = 3.5;

    s = c.q.sum();
    p = c.q.product();
    check(s, 7.0, "queue sum");
    check(p, 10.5, "queue product");

    s = c.d.sum();
    p = c.d.product();
    check(s, 7.0, "darray sum");
    check(p, 10.5, "darray product");

    if (!failed)
      $display("PASSED");
  end
endmodule
