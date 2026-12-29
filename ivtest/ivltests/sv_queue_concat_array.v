// An item of an unpacked array concatenation may itself be a queue, a
// slice of a queue or a dynamic array (IEEE 1800-2017 10.10). Its elements
// are inserted in order.

module top;

  bit failed = 0;

  `define CHK(cond) \
    if (!(cond)) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  int q[$], r[$];
  int d[], e[];
  int bq[$:3];
  real rq[$];
  string sq[$];
  logic [7:0] lq[$];
  bit [3:0] bq4[$];

  function automatic int count(input int a[$]);
    int t[$];
    t = {a, a};
    return t.size();
  endfunction

  initial begin
    q = {1, 2};
    r = {q, q};
    `CHK(r.size() === 4 && r[0] === 1 && r[1] === 2 && r[2] === 1 && r[3] === 2);
    q[0] = 9;
    `CHK(r[0] === 1 && r[2] === 1);
    q[0] = 1;

    // Append and prepend, reading the old value of the target.
    q = {q, 3};
    `CHK(q.size() === 3 && q[0] === 1 && q[1] === 2 && q[2] === 3);
    q = {0, q};
    `CHK(q.size() === 4 && q[0] === 0 && q[3] === 3);

    // Rotate with a slice and a word select.
    q = {1, 2, 3};
    q = {q[1:$], q[0]};
    `CHK(q.size() === 3 && q[0] === 2 && q[1] === 3 && q[2] === 1);

    r = {q, 4, q};
    `CHK(r.size() === 7 && r[3] === 4 && r[4] === 2 && r[6] === 1);

    // An empty item adds no elements.
    e = {};
    r = {e, 5, e};
    `CHK(r.size() === 1 && r[0] === 5);

    // Dynamic array items and target.
    d = '{10, 20};
    r = {d, q};
    `CHK(r.size() === 5 && r[0] === 10 && r[1] === 20 && r[2] === 2);
    d = {q, d};
    `CHK(d.size() === 5 && d[0] === 2 && d[3] === 10 && d[4] === 20);
    q[0] = 9;
    `CHK(d[0] === 2);
    d[0] = 8;
    `CHK(q[0] === 9);
    q[0] = 2;
    d[0] = 2;
    d = new[6](d);
    `CHK(d.size() === 6 && d[4] === 20 && d[5] === 0);

    // A bounded queue keeps the first elements.
    bq = {q, q};
    `CHK(bq.size() === 4 && bq[0] === 2 && bq[3] === 2);

    rq = {1.5};
    rq = {rq, 2.25, rq};
    `CHK(rq.size() === 3 && rq[0] == 1.5 && rq[1] == 2.25 && rq[2] == 1.5);

    sq = {"a"};
    sq = {"z", sq, sq};
    `CHK(sq.size() === 3 && sq[0] == "z" && sq[1] == "a" && sq[2] == "a");

    lq = {8'bxxxx_zzzz};
    lq = {lq, 8'h5a};
    `CHK(lq.size() === 2 && lq[0] === 8'bxxxx_zzzz && lq[1] === 8'h5a);
    bq4 = {4'h3};
    bq4 = {bq4, 8'hf5};
    `CHK(bq4.size() === 2 && bq4[0] === 4'h3 && bq4[1] === 4'h5);

    `CHK(count(q) === 6);
    `CHK(count({q, 7}) === 8);

    if (!failed)
      $display("PASSED");
  end
endmodule
