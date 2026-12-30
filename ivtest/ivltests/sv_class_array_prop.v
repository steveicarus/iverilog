// Check reading the properties of an element of an array of objects.

module test;
  class S;
    int w = 3;
  endclass

  typedef struct packed {
    logic [3:0] a;
    bit [3:0] b;
  } st_t;

  class B;
    int v;
    real r;
    string s;
    logic [7:0] l = 8'hA5;
    int fa[3];
    int da[];
    int q[$];
    string qs[$];
    S o;
    st_t p = 8'hC3;
    static int st = 77;
    const int cc = 8;

    function new(int k);
      v = k;
      r = k + 0.5;
      s = $sformatf("s%0d", k);
      fa[1] = k * 2;
      da = new[2];
      da[1] = k * 3;
      q.push_back(k);
      q.push_back(k + 1);
      qs.push_back("qq");
      o = new;
    endfunction
  endclass

  B ba[2];
  B bm[2:1][3];
  B t;
  S o;
  int i = 1;
  int n = 0;
  int sum = 0;
  bit failed = 1'b0;

  function automatic int next();
    n++;
    return 1;
  endfunction

  `define check(val, exp) \
    if ((val) != (exp)) begin \
      $display("FAILED(%0d): %s", `__LINE__, `"val`"); \
      failed = 1'b1; \
    end

  initial begin
    ba[0] = new(3);
    ba[1] = new(6);
    bm[1][2] = new(12);

    `check(ba[i].v, 6)
    `check(ba[0].v, 3)
    `check(ba[i-1].v, 3)
    `check(bm[i][i+1].v, 12)
    `check(ba[i].r, 6.5)
    `check(ba[1].s, "s6")
    `check(ba[i].l, 8'hA5)
    `check(ba[i].l[7:4], 4'hA)
    `check(ba[i].l[i], 1'b0)
    `check(ba[i].fa[1], 12)
    `check(ba[i].da[i], 18)
    `check(ba[i].q[1], 7)
    `check(ba[i].qs[0], "qq")
    `check(ba[i].p, 8'hC3)
    `check(ba[i].p.a, 4'hC)
    `check(ba[i].st, 77)
    `check(ba[i].cc, 8)
    `check(ba[0].q[ba[1].v-5], 4)

    o = ba[i].o;
    `check(o.w, 3)

    `check(ba[i].q.size(), 2)
    `check(ba[i].da.size(), 2)
    `check(ba[i].s.len(), 2)
    `check(ba[i].q.pop_back(), 7)
    `check(ba[1].q.size(), 1)
    `check(ba[0].q.size(), 2)

    // The index is evaluated once.
    `check(ba[next()].v + 1, 7)
    `check(n, 1)

    foreach (ba[k]) sum += ba[k].v;
    `check(sum, 9)

    // An index outside the array gives null.
    t = ba[7];
    `check(t == null, 1'b1)

    if (!failed) $display("PASSED");
  end
endmodule
