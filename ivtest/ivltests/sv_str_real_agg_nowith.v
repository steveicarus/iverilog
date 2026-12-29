// min()/max()/unique()/unique_index() without a with clause on real and
// string queues and dynamic arrays (IEEE 1800-2023 7.12.1).

module test;

  class C;
    string sq[$];
    real rq[$];
    string sd[];
    real rd[];
    static string ssq[$];
    static real rsq[$];
    static string ssd[];
    static real rsd[];
  endclass

  C c;
  string sq[$];
  real rq[$];
  string sd[];
  real rd[];
  string sr[$];
  real rr[$];
  int ir[$];
  integer failed = 0;

  `define CHECK_INT(actual, exp, label, what) \
    if ((actual) !== (exp)) begin \
      $display("FAILED: %s %s expected %0d, got %0d", label, what, exp, actual); \
      failed = 1; \
    end

  `define CHECK_STR(actual, exp, label, what) \
    if ((actual) != (exp)) begin \
      $display("FAILED: %s %s expected '%s', got '%s'", label, what, exp, actual); \
      failed = 1; \
    end

  `define CHECK_REAL(actual, exp, label, what) \
    if ((actual) != (exp)) begin \
      $display("FAILED: %s %s expected %g, got %g", label, what, exp, actual); \
      failed = 1; \
    end

  `define CHECK_STR_AGG(container, label) \
    sr = container.min(); \
    `CHECK_INT(sr.size(), 1, label, "min size") \
    if (sr.size() == 1) `CHECK_STR(sr[0], "", label, "min") \
    sr = container.max(); \
    `CHECK_INT(sr.size(), 1, label, "max size") \
    if (sr.size() == 1) `CHECK_STR(sr[0], "pear", label, "max") \
    sr = container.unique(); \
    `CHECK_INT(sr.size(), 4, label, "unique size") \
    sr.sort(); \
    if (sr.size() == 4) begin \
      `CHECK_STR(sr[0], "", label, "unique [0]") \
      `CHECK_STR(sr[1], "apple", label, "unique [1]") \
      `CHECK_STR(sr[2], "banana", label, "unique [2]") \
      `CHECK_STR(sr[3], "pear", label, "unique [3]") \
    end \
    ir = container.unique_index(); \
    `CHECK_INT(ir.size(), 4, label, "unique_index size") \
    ir.sort(); \
    if (ir.size() == 4) begin \
      if (!((ir[0] == 0 && ir[1] == 1 && ir[2] == 2 && ir[3] == 4) || \
            (ir[0] == 1 && ir[1] == 2 && ir[2] == 3 && ir[3] == 4))) begin \
        $display("FAILED: %s unique_index got %0d,%0d,%0d,%0d", label, \
                 ir[0], ir[1], ir[2], ir[3]); \
        failed = 1; \
      end \
    end

  `define CHECK_REAL_AGG(container, label) \
    rr = container.min(); \
    `CHECK_INT(rr.size(), 1, label, "min size") \
    if (rr.size() == 1) `CHECK_REAL(rr[0], -2.0, label, "min") \
    rr = container.max(); \
    `CHECK_INT(rr.size(), 1, label, "max size") \
    if (rr.size() == 1) `CHECK_REAL(rr[0], 3.0, label, "max") \
    rr = container.unique(); \
    `CHECK_INT(rr.size(), 4, label, "unique size") \
    rr.sort(); \
    if (rr.size() == 4) begin \
      `CHECK_REAL(rr[0], -2.0, label, "unique [0]") \
      `CHECK_REAL(rr[1], 0.0, label, "unique [1]") \
      `CHECK_REAL(rr[2], 1.0, label, "unique [2]") \
      `CHECK_REAL(rr[3], 3.0, label, "unique [3]") \
    end \
    ir = container.unique_index(); \
    `CHECK_INT(ir.size(), 4, label, "unique_index size") \
    ir.sort(); \
    if (ir.size() == 4) begin \
      if (!((ir[0] == 0 && ir[1] == 1 && ir[2] == 2 && ir[3] == 4) || \
            (ir[0] == 1 && ir[1] == 2 && ir[2] == 3 && ir[3] == 4))) begin \
        $display("FAILED: %s unique_index got %0d,%0d,%0d,%0d", label, \
                 ir[0], ir[1], ir[2], ir[3]); \
        failed = 1; \
      end \
    end

  `define CHECK_EMPTY_STR_AGG(container, label) \
    sr = container.min(); \
    `CHECK_INT(sr.size(), 0, label, "min empty size") \
    sr = container.max(); \
    `CHECK_INT(sr.size(), 0, label, "max empty size") \
    sr = container.unique(); \
    `CHECK_INT(sr.size(), 0, label, "unique empty size") \
    ir = container.unique_index(); \
    `CHECK_INT(ir.size(), 0, label, "unique_index empty size")

  `define CHECK_EMPTY_REAL_AGG(container, label) \
    rr = container.min(); \
    `CHECK_INT(rr.size(), 0, label, "min empty size") \
    rr = container.max(); \
    `CHECK_INT(rr.size(), 0, label, "max empty size") \
    rr = container.unique(); \
    `CHECK_INT(rr.size(), 0, label, "unique empty size") \
    ir = container.unique_index(); \
    `CHECK_INT(ir.size(), 0, label, "unique_index empty size")

  function automatic int count_unique(input string values[$]);
    string unique_values[$];
    unique_values = values.unique();
    return unique_values.size();
  endfunction

  initial begin
    c = new;

    sq = '{"pear", "", "apple", "pear", "banana"};
    rq = '{3.0, 0.0, 1.0, 3.0, -2.0};
    sd = new[5];
    sd[0] = "pear"; sd[1] = ""; sd[2] = "apple";
    sd[3] = "pear"; sd[4] = "banana";
    rd = new[5];
    rd[0] = 3.0; rd[1] = 0.0; rd[2] = 1.0;
    rd[3] = 3.0; rd[4] = -2.0;

    c.sq = sq;
    c.rq = rq;
    c.sd = sd;
    c.rd = rd;
    C::ssq = sq;
    C::rsq = rq;
    C::ssd = sd;
    C::rsd = rd;

    `CHECK_STR_AGG(sq, "local string queue")
    `CHECK_REAL_AGG(rq, "local real queue")
    `CHECK_STR_AGG(sd, "local string darray")
    `CHECK_REAL_AGG(rd, "local real darray")
    `CHECK_STR_AGG(c.sq, "property string queue")
    `CHECK_REAL_AGG(c.rq, "property real queue")
    `CHECK_STR_AGG(c.sd, "property string darray")
    `CHECK_REAL_AGG(c.rd, "property real darray")
    `CHECK_STR_AGG(C::ssq, "static string queue")
    `CHECK_REAL_AGG(C::rsq, "static real queue")
    `CHECK_STR_AGG(C::ssd, "static string darray")
    `CHECK_REAL_AGG(C::rsd, "static real darray")
    `CHECK_INT(count_unique(c.sq), 4, "function argument string queue", "unique size")

    sq.delete();
    rq.delete();
    sd = new[0];
    rd = new[0];
    c.sq.delete();
    c.rq.delete();
    c.sd = new[0];
    c.rd = new[0];
    C::ssq.delete();
    C::rsq.delete();
    C::ssd = new[0];
    C::rsd = new[0];

    `CHECK_EMPTY_STR_AGG(sq, "empty local string queue")
    `CHECK_EMPTY_REAL_AGG(rq, "empty local real queue")
    `CHECK_EMPTY_STR_AGG(sd, "empty local string darray")
    `CHECK_EMPTY_REAL_AGG(rd, "empty local real darray")
    `CHECK_EMPTY_STR_AGG(c.sq, "empty property string queue")
    `CHECK_EMPTY_REAL_AGG(c.rq, "empty property real queue")
    `CHECK_EMPTY_STR_AGG(c.sd, "empty property string darray")
    `CHECK_EMPTY_REAL_AGG(c.rd, "empty property real darray")
    `CHECK_EMPTY_STR_AGG(C::ssq, "empty static string queue")
    `CHECK_EMPTY_REAL_AGG(C::rsq, "empty static real queue")
    `CHECK_EMPTY_STR_AGG(C::ssd, "empty static string darray")
    `CHECK_EMPTY_REAL_AGG(C::rsd, "empty static real darray")

    c.sq = '{"only"};
    c.rq = '{-4.5};
    c.sd = new[1];
    c.sd[0] = "one";
    c.rd = new[1];
    c.rd[0] = 2.5;
    sr = c.sq.max();
    `CHECK_INT(sr.size(), 1, "single string queue", "max size")
    if (sr.size() == 1) `CHECK_STR(sr[0], "only", "single string queue", "max")
    rr = c.rq.min();
    `CHECK_INT(rr.size(), 1, "single real queue", "min size")
    if (rr.size() == 1) `CHECK_REAL(rr[0], -4.5, "single real queue", "min")
    ir = c.sd.unique_index();
    `CHECK_INT(ir.size(), 1, "single string darray", "unique_index size")
    if (ir.size() == 1) `CHECK_INT(ir[0], 0, "single string darray", "unique_index [0]")
    rr = c.rd.max();
    `CHECK_INT(rr.size(), 1, "single real darray", "max size")
    if (rr.size() == 1) `CHECK_REAL(rr[0], 2.5, "single real darray", "max")

    if (!failed) $display("PASSED");
  end

endmodule
