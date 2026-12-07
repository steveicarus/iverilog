// Copies between queues and dynamic arrays with the same element type,
// including array locator results and empty assignment patterns.

module test;

  int q[$];
  int d[];
  int r[$];
  int id[];
  integer failed = 0;

  initial begin
    q = '{1, 2, 3};

    d = q;
    if (d.size() != 3 || d[0] != 1 || d[2] != 3) begin
      $display("FAILED: queue to darray");
      failed = 1;
    end

    r = q.min();
    if (r.size() != 1 || r[0] != 1) begin
      $display("FAILED: locator result to queue");
      failed = 1;
    end

    id = q.min();
    if (id.size() != 1 || id[0] != 1) begin
      $display("FAILED: locator result to darray");
      failed = 1;
    end

    q = '{};
    if (q.size() != 0) begin
      $display("FAILED: empty assignment pattern");
      failed = 1;
    end

    if (!failed) $display("PASSED");
  end

endmodule
