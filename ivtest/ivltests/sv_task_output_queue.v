// Check output and inout arguments of tasks with queue types.

module test;

  typedef int int_q[$];

  class Holder;
    int q[$];
  endclass

  class Item;
    int v;
  endclass

  reg failed = 1'b0;

  `define check_q(q, n0, n1) \
    if (q.size() != 2 || q[0] !== n0 || q[1] !== n1) begin \
      $display("FAILED(%0d): q.size=%0d q0=%0d q1=%0d", \
               `__LINE__, q.size(), q[0], q[1]); \
      failed = 1'b1; \
    end

  task make_q(output int q[$]);
    q = '{1, 2, 3};
  endtask

  task make_nonansi;
    output int q[$];
    q = '{4, 5};
  endtask

  task make_typedef(output int_q q);
    q = '{6, 7};
  endtask

  task make_string_q(output string q[$]);
    q = '{"a", "b"};
  endtask

  task make_assoc(output int a[string]);
    a["x"] = 9;
  endtask

  task append_q(inout int q[$]);
    q.push_back(8);
  endtask

  task automatic make_auto(output int q[$], output int d[]);
    q = '{10, 11};
    d = new[2];
    d[0] = 12;
    d[1] = 13;
  endtask

  task automatic make_auto_caller();
    int q[$];
    int d[];
    Holder h;
    make_auto(q, d);
    `check_q(q, 10, 11)
    append_auto(q);
    if (q.size() != 3 || q[0] != 10 || q[2] != 16) begin
      $display("FAILED: automatic inout q.size=%0d q0=%0d q2=%0d",
               q.size(), q[0], q[2]);
      failed = 1'b1;
    end
    if (d.size() != 2 || d[0] != 12 || d[1] != 13) begin
      $display("FAILED: automatic caller d.size=%0d d0=%0d d1=%0d",
               d.size(), d[0], d[1]);
      failed = 1'b1;
    end
    clear_q(q);
    if (q.size() != 0) begin
      $display("FAILED: automatic clear q.size=%0d", q.size());
      failed = 1'b1;
    end
    h = new;
    make_prop_auto(h.q);
    `check_q(h.q, 17, 18)
  endtask

  task make_prop(output int q[$]);
    q = '{14, 15};
  endtask

  task automatic make_prop_auto(output int q[$]);
    q = '{17, 18};
  endtask

  task automatic append_auto(inout int q[$]);
    q.push_back(16);
  endtask

  task clear_q(output int q[$]);
    q = {};
  endtask

  task make_to_darray(output int d[], input int q[$]);
    d = new[2];
    d[0] = q[0];
    d[1] = q[1];
  endtask

  task make_to_queue(output int q[$], input int d[]);
    q = '{d[0], d[1]};
  endtask

  task make_q_to_d(output int q[$]);
    q = '{22, 23};
  endtask

  task make_d_to_q(output int d[]);
    d = new[2];
    d[0] = 24;
    d[1] = 25;
  endtask

  task make_bounded(output int q[$]);
    q = '{30, 31, 32};
  endtask

  task make_real_q(output real q[$]);
    q = '{1.5, 2.5};
  endtask

  task automatic make_class_q(output Item q[$]);
    Item a, b;
    a = new;
    a.v = 3;
    b = new;
    b.v = 4;
    q = '{a, b};
  endtask

  int q[$];
  int d[];
  int a[string];
  int bq[$:2];
  string sq[$];
  real rq[$];
  Item cq[$];
  Holder h;

  initial begin
    make_q(q);
    if (q.size() != 3 || q[0] != 1 || q[2] != 3) begin
      $display("FAILED: q.size=%0d q0=%0d q2=%0d", q.size(), q[0], q[2]);
      failed = 1'b1;
    end

    make_nonansi(q);
    `check_q(q, 4, 5)

    make_typedef(q);
    `check_q(q, 6, 7)

    q = '{7, 8};
    append_q(q);
    if (q.size() != 3 || q[2] != 8) begin
      $display("FAILED: inout q.size=%0d q2=%0d", q.size(), q[2]);
      failed = 1'b1;
    end

    make_string_q(sq);
    if (sq.size() != 2 || sq[0] != "a" || sq[1] != "b") begin
      $display("FAILED: sq.size=%0d sq0=%s sq1=%s",
               sq.size(), sq[0], sq[1]);
      failed = 1'b1;
    end

    make_assoc(a);
    if (a.size() != 1 || a["x"] != 9) begin
      $display("FAILED: assoc size=%0d x=%0d", a.size(), a["x"]);
      failed = 1'b1;
    end

    make_auto(q, d);
    `check_q(q, 10, 11)
    if (d.size() != 2 || d[0] != 12 || d[1] != 13) begin
      $display("FAILED: auto d.size=%0d d0=%0d d1=%0d",
               d.size(), d[0], d[1]);
      failed = 1'b1;
    end

    make_auto_caller();

    h = new;
    make_prop(h.q);
    `check_q(h.q, 14, 15)

    q = '{20, 21};
    make_to_darray(d, q);
    if (d.size() != 2 || d[0] != 20 || d[1] != 21) begin
      $display("FAILED: to darray d.size=%0d d0=%0d d1=%0d",
               d.size(), d[0], d[1]);
      failed = 1'b1;
    end

    d = new[2];
    d[0] = 30;
    d[1] = 31;
    make_to_queue(q, d);
    `check_q(q, 30, 31)

    make_q_to_d(d);
    if (d.size() != 2 || d[0] != 22 || d[1] != 23) begin
      $display("FAILED: q to darray d.size=%0d d0=%0d d1=%0d",
               d.size(), d[0], d[1]);
      failed = 1'b1;
    end

    make_d_to_q(q);
    `check_q(q, 24, 25)

    make_bounded(bq);
    if (bq.size() != 3 || bq[0] != 30 || bq[2] != 32) begin
      $display("FAILED: bounded q.size=%0d q0=%0d q2=%0d",
               bq.size(), bq[0], bq[2]);
      failed = 1'b1;
    end

    make_real_q(rq);
    if (rq.size() != 2 || rq[0] != 1.5 || rq[1] != 2.5) begin
      $display("FAILED: real q.size=%0d q0=%g q1=%g",
               rq.size(), rq[0], rq[1]);
      failed = 1'b1;
    end

    make_class_q(cq);
    if (cq.size() != 2) begin
      $display("FAILED: class q.size=%0d", cq.size());
      failed = 1'b1;
    end else begin
      Item c0, c1;
      c0 = cq[0];
      c1 = cq[1];
      if (c0.v != 3 || c1.v != 4) begin
        $display("FAILED: class q0=%0d q1=%0d", c0.v, c1.v);
        failed = 1'b1;
      end
    end

    clear_q(q);
    if (q.size() != 0) begin
      $display("FAILED: static clear q.size=%0d", q.size());
      failed = 1'b1;
    end

    if (!failed)
      $display("PASSED");
  end

endmodule
