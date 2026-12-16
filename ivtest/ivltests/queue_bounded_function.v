// Both directions of a function call use the destination queue bound.
module test;
  typedef int pair_t[$:1];
  int src[$], all_items[$];
  pair_t dst;
  int n;
  bit failed = 0;

  function automatic int take(input pair_t q);
    take = q.size();
    if (q.size()) q[0] = 99;
  endfunction

  function int send(input int first, output int q[$]);
    q = '{first, 7, 12};
    return q.size();
  endfunction

  function automatic int append(inout int q[$]);
    q.push_back(12);
    return q.size();
  endfunction

  function automatic int change(inout pair_t q);
    q[1] = 8;
    return q.size();
  endfunction

  initial begin
    if (take(src) !== 0) failed = 1;
    src = '{4, 7};
    if (take(src) !== 2 || src[0] !== 4) failed = 1;
    src.push_back(12);
    n = take(src);
    if (n !== 2 || src.size() !== 3 || src[0] !== 4 || src[2] !== 12) begin
      $display("FAILED: bounded input");
      failed = 1;
    end

    n = send(4, dst);
    if (n !== 3 || dst.size() !== 2 || dst[0] !== 4 || dst[1] !== 7) begin
      $display("FAILED: bounded output destination");
      failed = 1;
    end

    n = send(9, all_items);
    if (n !== 3 || all_items.size() !== 3 || all_items[0] !== 9 ||
        all_items[2] !== 12 || dst[0] !== 4) begin
      $display("FAILED: static output shared between calls");
      failed = 1;
    end

    dst = '{4, 7};
    n = append(dst);
    if (n !== 3 || dst.size() !== 2 || dst[0] !== 4 || dst[1] !== 7) begin
      $display("FAILED: inout copy-out");
      failed = 1;
    end

    n = change(src);
    if (n !== 2 || src.size() !== 2 || src[0] !== 4 || src[1] !== 8) begin
      $display("FAILED: inout copy-in");
      failed = 1;
    end

    if (!failed) $display("PASSED");
  end
endmodule
