// Regression: unique()/unique_index() with a with clause group by the
// expression value and keep the first element of each group.

module test;

  bit failed = 0;

  `define CHK(cond) \
    if (!(cond)) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  class C;
    int q[$];
    int d[];
    string sd[];
    static int sq[$];
  endclass

  int q[$];
  int a[];
  int r[$];
  integer iq[$];
  integer ir[$];
  integer ir2[$];
  real rq[$];
  real rr[$];
  string sq2[$];
  string sr[$];
  C c;

  initial begin
    q = '{4, 7, 2, 5, 7, 1, 6, 3, 1};
    a = '{4, 7, 2, 5, 7, 1, 6, 3, 1};

    // item > 2 has two values, so two groups: first 1 at 0, first 0 at 2.
    r = q.unique() with (item > 2);
    `CHK(r.size == 2);
    `CHK(r[0] == 4);
    `CHK(r[1] == 2);
    r = q.unique_index() with (item > 2);
    `CHK(r.size == 2);
    `CHK(r[0] == 0);
    `CHK(r[1] == 2);

    r = a.unique() with (item > 2);
    `CHK(r.size == 2);
    `CHK(r[0] == 4);
    `CHK(r[1] == 2);
    r = a.unique_index() with (item > 2);
    `CHK(r.size == 2);
    `CHK(r[0] == 0);
    `CHK(r[1] == 2);

    // A four-state key adds a group for the undefined result.
    iq = '{4, 7, 2, 5, 1'bx};
    ir = iq.unique() with (item > 2);
    `CHK(ir.size == 3);
    `CHK(ir[0] == 4);
    `CHK(ir[1] == 2);
    `CHK(ir[2] === 1'bx);
    r = iq.unique_index() with (item > 2);
    `CHK(r.size == 3);
    `CHK(r[0] == 0);
    `CHK(r[1] == 2);
    `CHK(r[2] == 4);

    // X and Z are different key values.
    iq = '{4, 1'bx, 1'bz, 4};
    ir = iq.unique() with (item);
    `CHK(ir.size == 3);
    `CHK(ir[0] == 4);
    `CHK(ir[1] === 1'bx);
    `CHK(ir[2] === 1'bz);

    // The item itself as key matches the plain unique() result.
    iq = '{4, 7, 2, 5, 7, 1};
    ir = iq.unique() with (item);
    ir2 = iq.unique();
    `CHK(ir.size == ir2.size);
    `CHK(ir[0] == 4 && ir[1] == 7 && ir[2] == 2 && ir[3] == 5 && ir[4] == 1);

    // A real key keeps its own value.
    q = '{4, 7, 2, 5};
    r = q.unique() with (item * 1.5);
    `CHK(r.size == 4);
    r = q.unique_index() with (item * 1.5);
    `CHK(r.size == 4);
    `CHK(r[0] == 0 && r[3] == 3);

    // A key narrower than the element.
    q = '{1, 5, 2, 6, 3};
    r = q.unique() with (item[1:0]);
    `CHK(r.size == 3);
    `CHK(r[0] == 1 && r[1] == 2 && r[2] == 3);

    // Real and string elements with a vector key.
    rq.push_back(1.5); rq.push_back(2.5); rq.push_back(1.5);
    rr = rq.unique() with (item > 2.0);
    `CHK(rr.size == 2);
    `CHK(rr[0] == 1.5 && rr[1] == 2.5);
    sq2 = '{"a", "b", "a", "c"};
    sr = sq2.unique() with (item == "a");
    `CHK(sr.size == 2);
    `CHK(sr[0] == "a" && sr[1] == "b");

    // A string key keeps the first occurrence of each distinct string.
    sr = sq2.unique() with (item);
    `CHK(sr.size == 3);
    `CHK(sr[0] == "a" && sr[1] == "b" && sr[2] == "c");
    r = sq2.unique_index() with (item);
    `CHK(r.size == 3);
    `CHK(r[0] == 0 && r[1] == 1 && r[2] == 3);

    // Class properties and static properties.
    c = new;
    c.q = '{4, 7, 2, 5, 7, 1, 6, 3, 1};
    r = c.q.unique() with (item > 2);
    `CHK(r.size == 2);
    `CHK(r[0] == 4 && r[1] == 2);
    r = c.q.unique_index() with (item > 2);
    `CHK(r.size == 2);
    `CHK(r[0] == 0 && r[1] == 2);
    c.d = '{4, 7, 2, 5, 7};
    r = c.d.unique() with (item > 2);
    `CHK(r.size == 2);
    `CHK(r[0] == 4 && r[1] == 2);
    c.sd = '{"bb", "bb", "b"};
    sr = c.sd.unique() with (item);
    `CHK(sr.size == 2);
    `CHK(sr[0] == "bb" && sr[1] == "b");
    r = c.sd.unique_index() with (item);
    `CHK(r.size == 2);
    `CHK(r[0] == 0 && r[1] == 2);
    C::sq = '{4, 7, 2, 5, 7};
    r = C::sq.unique() with (item > 2);
    `CHK(r.size == 2);
    `CHK(r[0] == 4 && r[1] == 2);

    // Empty, single element and all-equal keys.
    sq2.delete();
    sr = sq2.unique() with (item);
    `CHK(sr.size == 0);
    r = sq2.unique_index() with (item);
    `CHK(r.size == 0);
    q.delete();
    r = q.unique() with (item > 2);
    `CHK(r.size == 0);
    q.push_back(9);
    r = q.unique() with (item > 2);
    `CHK(r.size == 1);
    `CHK(r[0] == 9);
    q.push_back(8); q.push_back(7);
    r = q.unique() with (item > 2);
    `CHK(r.size == 1);
    `CHK(r[0] == 9);
    r = q.unique_index() with (item > 2);
    `CHK(r.size == 1);
    `CHK(r[0] == 0);

    if (!failed)
      $display("PASSED");
  end
endmodule
