// Whole-queue assignment uses the bound of the destination property.
module test;
  typedef int queue_t[$];

  class C;
    int q[$:1];
    int unbounded[$];
    real rq[$:1];
    string sq[$:1];
  endclass

  C c;
  queue_t src;
  real rr[$];
  string ss[$];

  function automatic queue_t get_queue();
    return src;
  endfunction

  bit failed = 1'b0;
  task check(bit ok, string what);
    if (!ok) begin
      $display("FAILED: %s", what);
      failed = 1'b1;
    end
  endtask

  initial begin
    c = new;
    src = '{11, 22, 33};
    c.q = src;
    src[0] = 44;
    check(c.q.size() == 2 && c.q[0] == 11 && c.q[1] == 22 &&
          src.size() == 3 && src[2] == 33, "variable");

    c.unbounded = src;
    c.q = c.unbounded;
    c.unbounded[0] = 55;
    check(c.q.size() == 2 && c.q[0] == 44 && c.q[1] == 22 &&
          c.unbounded.size() == 3 && c.unbounded[2] == 33, "property");

    src.push_back(66);
    c.q = src[1:3];
    check(c.q.size() == 2 && c.q[0] == 22 && c.q[1] == 33, "slice");
    c.q = get_queue();
    check(c.q.size() == 2 && c.q[0] == 44 && c.q[1] == 22 &&
          src.size() == 4, "function result");

    rr = '{1.5, 2.5, 3.5};
    c.rq = rr;
    check(c.rq.size() == 2 && c.rq[0] == 1.5 && c.rq[1] == 2.5 &&
          rr.size() == 3, "real queue");
    ss = '{"a", "b", "c"};
    c.sq = ss;
    check(c.sq.size() == 2 && c.sq[0] == "a" && c.sq[1] == "b" &&
          ss.size() == 3, "string queue");

    src = '{77, 88};
    c.q = src;
    c.q = c.q;
    check(c.q.size() == 2 && c.q[0] == 77 && c.q[1] == 88, "self assignment");

    src = '{77};
    c.q = src;
    src.delete();
    check(c.q.size() == 1 && c.q[0] == 77, "short copy");
    c.q = src;
    check(c.q.size() == 0, "empty copy");

    if (!failed)
      $display("PASSED");
  end
endmodule
