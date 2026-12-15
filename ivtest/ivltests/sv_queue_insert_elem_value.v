// Check that insert() uses the index even when the value reads an
// element of a queue.

module test;
  int iq[$];
  real rq[$];
  string sq[$];
  bit failed = 0;

  initial begin
    iq = '{10, 11, 12};
    iq.insert(0, iq[2]);
    if (iq.size() != 4 || iq[0] != 12 || iq[1] != 10 || iq[3] != 12) begin
      $display("FAILED: iq is %p", iq);
      failed = 1;
    end

    rq = '{1.0, 2.0, 3.0};
    rq.insert(1, rq[2]);
    if (rq.size() != 4 || rq[1] != 3.0 || rq[3] != 3.0) begin
      $display("FAILED: rq is %p", rq);
      failed = 1;
    end

    sq = '{"a", "b", "c"};
    sq.insert(0, sq[2]);
    if (sq.size() != 4 || sq[0] != "c" || sq[1] != "a" || sq[3] != "c") begin
      $display("FAILED: sq is %p", sq);
      failed = 1;
    end

    if (!failed)
      $display("PASSED");
  end
endmodule
