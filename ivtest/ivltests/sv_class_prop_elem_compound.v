// Compound assignment and increment/decrement on elements of queue and
// dynamic array class properties. Results are compared with plain arrays.

module test;

  class C;
    int q[$];
    int d[];
    bit bq[$];
    logic [3:0] lq[$];
    real r[$];
    real rd[];
    static int sq[$];
  endclass

  C c;
  int pq[$];
  int pd[];
  real pr[$];
  int calls = 0;
  bit failed = 0;

  `define CHK(cond) \
    if (!(cond)) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  function int idx();
    calls += 1;
    return 1;
  endfunction

  initial begin
    c = new;
    c.q = '{10, 20, 30};
    pq = '{10, 20, 30};
    c.d = new[3];
    pd = new[3];
    c.d[0] = 10; c.d[1] = 20; c.d[2] = 30;
    pd[0] = 10; pd[1] = 20; pd[2] = 30;
    c.bq = '{1, 0};
    c.lq = '{4'b1010, 4'b0101};
    c.r.push_back(1.5); c.r.push_back(2.5);
    pr.push_back(1.5); pr.push_back(2.5);
    c.rd = new[2];
    c.rd[0] = 1.5; c.rd[1] = 2.5;
    C::sq = '{5, 6};

    c.q[0] += 5;   pq[0] += 5;
    c.q[1] -= 3;   pq[1] -= 3;
    c.q[2] *= 2;   pq[2] *= 2;
    c.q[0] /= 3;   pq[0] /= 3;
    c.q[1] %= 4;   pq[1] %= 4;
    c.q[2] &= 12;  pq[2] &= 12;
    c.q[0] |= 1;   pq[0] |= 1;
    c.q[1] ^= 3;   pq[1] ^= 3;
    c.q[2] <<= 1;  pq[2] <<= 1;
    c.q[0] >>= 1;  pq[0] >>= 1;
    c.q[1] <<<= 1; pq[1] <<<= 1;
    c.q[2] >>>= 1; pq[2] >>>= 1;
    `CHK(c.q[0] == pq[0] && c.q[1] == pq[1] && c.q[2] == pq[2]);

    c.d[0] += 7;   pd[0] += 7;
    c.d[1]++;      pd[1]++;
    c.d[2]--;      pd[2]--;
    ++c.d[0];      ++pd[0];
    --c.d[1];      --pd[1];
    `CHK(c.d[0] == pd[0] && c.d[1] == pd[1] && c.d[2] == pd[2]);

    c.bq[0] += 1;
    `CHK(c.bq[0] == 0);
    c.bq[1] |= 1;
    `CHK(c.bq[1] == 1);
    c.lq[0] ^= 4'b1111;
    `CHK(c.lq[0] == 4'b0101);
    c.lq[1] <<= 1;
    `CHK(c.lq[1] == 4'b1010);

    c.r[0] += 1.0;  pr[0] += 1.0;
    c.r[1] *= 2.0;  pr[1] *= 2.0;
    c.r[0] -= 0.5;  pr[0] -= 0.5;
    c.r[1] /= 2.0;  pr[1] /= 2.0;
    `CHK(c.r[0] == pr[0] && c.r[1] == pr[1]);
    c.rd[0] += 1.0;
    `CHK(c.rd[0] == 2.5);
    c.rd[1]++;
    `CHK(c.rd[1] == 3.5);

    C::sq[0] += 1;
    C::sq[1]--;
    `CHK(C::sq[0] == 6 && C::sq[1] == 5);

    // The left-hand index is evaluated once (IEEE 1800-2023 11.4.1).
    c.q[idx()] += 5;
    `CHK(calls == 1);
    `CHK(c.q[1] == pq[1] + 5);
    c.q[idx()]++;
    `CHK(calls == 2);

    if (!failed)
      $display("PASSED");
  end
endmodule
