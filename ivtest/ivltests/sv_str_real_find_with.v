// find* with a `with` clause on string and real queues and dynamic arrays.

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

  initial begin
    sq.push_back("a");
    sq.push_back("b");
    sq.push_back("a");
    rq.push_back(1.0);
    rq.push_back(2.0);
    rq.push_back(3.0);
    sd = new[3];
    sd[0] = "a";
    sd[1] = "b";
    sd[2] = "c";
    rd = new[3];
    rd[0] = 1.0;
    rd[1] = 2.0;
    rd[2] = 3.0;

    c = new;
    c.sq.push_back("a");
    c.sq.push_back("b");
    c.rq.push_back(1.0);
    c.rq.push_back(3.0);
    c.sd = new[2];
    c.sd[0] = "a";
    c.sd[1] = "b";
    c.rd = new[2];
    c.rd[0] = 1.0;
    c.rd[1] = 3.0;

    sr = sq.find() with (item == "a");
    check_int(sr.size(), 2, "local queue string find size");
    check_str(sr[0], "a", "local queue string find value");
    ir = sq.find_index() with (item == "b");
    check_int(ir.size(), 1, "local queue string find_index size");
    check_int(ir[0], 1, "local queue string find_index value");
    sr = sq.find_first() with (item == "a");
    check_int(sr.size(), 1, "local queue string find_first size");
    check_str(sr[0], "a", "local queue string find_first value");
    sr = sq.find_last() with (item == "a");
    check_int(sr.size(), 1, "local queue string find_last size");
    check_str(sr[0], "a", "local queue string find_last value");

    ir = rq.find_index() with (item > 2.0);
    check_int(ir.size(), 1, "local queue real find_index size");
    check_int(ir[0], 2, "local queue real find_index value");
    ir = rq.find_index() with (item > 0.0);
    check_int(ir.size(), 3, "local queue real find_index all size");

    sr = sd.find() with (item == "c");
    check_int(sr.size(), 1, "local darray string find size");
    check_str(sr[0], "c", "local darray string find value");
    ir = rd.find_index() with (item > 1.5);
    check_int(ir.size(), 2, "local darray real find_index size");

    sr = c.sq.find() with (item == "b");
    check_int(sr.size(), 1, "prop queue string find size");
    check_str(sr[0], "b", "prop queue string find value");
    ir = c.rq.find_index() with (item > 2.0);
    check_int(ir.size(), 1, "prop queue real find_index size");
    check_int(ir[0], 1, "prop queue real find_index value");
    sr = c.sd.find() with (item == "a");
    check_int(sr.size(), 1, "prop darray string find size");
    ir = c.rd.find_index() with (item > 1.5);
    check_int(ir.size(), 1, "prop darray real find_index size");

    sq[0] = "ba";
    sq[1] = "ab";
    sq[2] = "b";
    ir = sq.find_index() with (item[1] == "b");
    check_int(ir.size(), 1, "local queue string item[1] find_index size");
    check_int(ir[0], 1, "local queue string item[1] find_index value");

    sd[0] = "ba";
    sd[1] = "ab";
    sd[2] = "b";
    sr = sd.find() with (item[1] == 0);
    check_int(sr.size(), 1, "local darray string item[1] find size");
    check_str(sr[0], "b", "local darray string item[1] find value");

    if (!failed)
      $display("PASSED");
  end
endmodule
