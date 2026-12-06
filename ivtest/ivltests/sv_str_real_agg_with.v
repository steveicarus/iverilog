// unique()/min()/max() with a `with` clause on string and real containers.

module test;

  class C;
    string sq[$];
    real rq[$];
    string sd[];
    real rd[];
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

  task check_int(input int got, input int expected, input string msg);
    if (got != expected) begin
      $display("FAILED: %s expected %0d got %0d", msg, expected, got);
      failed = 1;
    end
  endtask

  task check_str(input string got, input string expected, input string msg);
    if (got != expected) begin
      $display("FAILED: %s expected %s got %s", msg, expected, got);
      failed = 1;
    end
  endtask

  task check_real(input real got, input real expected, input string msg);
    if (got != expected) begin
      $display("FAILED: %s expected %f got %f", msg, expected, got);
      failed = 1;
    end
  endtask

  initial begin
    sq.push_back("b");
    sq.push_back("a");
    sq.push_back("b");
    rq.push_back(3.0);
    rq.push_back(1.0);
    rq.push_back(3.0);
    sd = new[3];
    sd[0] = "b";
    sd[1] = "a";
    sd[2] = "b";
    rd = new[3];
    rd[0] = 3.0;
    rd[1] = 1.0;
    rd[2] = 3.0;

    c = new;
    c.sq.push_back("b");
    c.sq.push_back("a");
    c.sq.push_back("b");
    c.rq.push_back(3.0);
    c.rq.push_back(1.0);
    c.rq.push_back(3.0);
    c.sd = new[3];
    c.sd[0] = "b";
    c.sd[1] = "a";
    c.sd[2] = "b";
    c.rd = new[3];
    c.rd[0] = 3.0;
    c.rd[1] = 1.0;
    c.rd[2] = 3.0;

    sr = sq.unique() with (item != "");
    check_int(sr.size(), 2, "local queue string unique size");
    check_str(sr[0], "b", "local queue string unique [0]");
    check_str(sr[1], "a", "local queue string unique [1]");
    ir = sq.unique_index() with (item != "");
    check_int(ir.size(), 3, "local queue string unique_index size");
    check_int(ir[0], 0, "local queue string unique_index [0]");
    check_int(ir[1], 1, "local queue string unique_index [1]");
    sr = sq.min() with (item != "");
    check_int(sr.size(), 1, "local queue string min size");
    check_str(sr[0], "a", "local queue string min value");
    sr = sq.max() with (item != "");
    check_int(sr.size(), 1, "local queue string max size");
    check_str(sr[0], "b", "local queue string max value");

    rr = rq.unique() with (item > 0.0);
    check_int(rr.size(), 2, "local queue real unique size");
    check_real(rr[0], 3.0, "local queue real unique [0]");
    check_real(rr[1], 1.0, "local queue real unique [1]");
    ir = rq.unique_index() with (item > 0.0);
    check_int(ir.size(), 3, "local queue real unique_index size");
    rr = rq.min() with (item > 0.0);
    check_int(rr.size(), 1, "local queue real min size");
    check_real(rr[0], 1.0, "local queue real min value");
    rr = rq.max() with (item > 0.0);
    check_int(rr.size(), 1, "local queue real max size");
    check_real(rr[0], 3.0, "local queue real max value");

    sr = sd.unique() with (item != "");
    check_int(sr.size(), 2, "local darray string unique size");
    check_str(sr[1], "a", "local darray string unique [1]");
    ir = sd.unique_index() with (item != "");
    check_int(ir.size(), 3, "local darray string unique_index size");
    sr = sd.min() with (item != "");
    check_str(sr[0], "a", "local darray string min value");
    sr = sd.max() with (item != "");
    check_str(sr[0], "b", "local darray string max value");
    rr = rd.unique() with (item > 0.0);
    check_int(rr.size(), 2, "local darray real unique size");
    rr = rd.min() with (item > 0.0);
    check_real(rr[0], 1.0, "local darray real min value");
    rr = rd.max() with (item > 0.0);
    check_real(rr[0], 3.0, "local darray real max value");

    sr = c.sq.unique() with (item != "");
    check_int(sr.size(), 2, "prop queue string unique size");
    check_str(sr[0], "b", "prop queue string unique [0]");
    ir = c.sq.unique_index() with (item != "");
    check_int(ir.size(), 3, "prop queue string unique_index size");
    sr = c.sq.min() with (item != "");
    check_str(sr[0], "a", "prop queue string min value");
    sr = c.sq.max() with (item != "");
    check_str(sr[0], "b", "prop queue string max value");
    rr = c.rq.unique() with (item > 0.0);
    check_int(rr.size(), 2, "prop queue real unique size");
    rr = c.rq.min() with (item > 0.0);
    check_real(rr[0], 1.0, "prop queue real min value");
    rr = c.rq.max() with (item > 0.0);
    check_real(rr[0], 3.0, "prop queue real max value");
    sr = c.sd.unique() with (item != "");
    check_int(sr.size(), 2, "prop darray string unique size");
    rr = c.rd.min() with (item > 0.0);
    check_real(rr[0], 1.0, "prop darray real min value");
    rr = c.rd.max() with (item > 0.0);
    check_real(rr[0], 3.0, "prop darray real max value");

    if (!failed)
      $display("PASSED");
  end
endmodule
