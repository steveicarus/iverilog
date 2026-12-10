// Using a real or string queue after a with clause ran on it empty must not
// change the queue element type: pushes stay, later reads see the data.

module test;

  string sq[$];
  string sr[$];
  real rq[$];
  real rr[$];
  int iq[$];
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
    sr = sq.find() with (item == "a");
    sq.push_back("a");
    sq.push_back("b");
    check_int(sq.size(), 2, "string queue size after with");
    sr = sq.find() with (item == "b");
    check_int(sr.size(), 1, "string find after with");
    if (sr.size() == 1) check_str(sr[0], "b", "string find value after with");

    rr = rq.find() with (item > 0.0);
    rq.push_back(2.0);
    rq.push_back(3.0);
    check_int(rq.size(), 2, "real queue size after with");
    if (rq.sum() != 5.0) begin
      $display("FAILED: real sum after with got %f", rq.sum());
      failed = 1;
    end
    if (rq.product() != 6.0) begin
      $display("FAILED: real product after with got %f", rq.product());
      failed = 1;
    end

    ir = iq.find_index() with (item > 0);
    iq.push_back(1);
    iq.push_back(2);
    check_int(iq.size(), 2, "int queue size after with");
    check_int(iq.sum(), 3, "int sum after with");

    if (!failed)
      $display("PASSED");
  end
endmodule
