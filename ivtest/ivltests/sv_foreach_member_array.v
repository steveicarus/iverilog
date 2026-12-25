// foreach accepts class member, struct member and hierarchical array names.

module sub;
  int a[3] = '{1, 2, 3};
  int m[2][3];
  if (1) begin : g
    int z[2];
  end
endmodule

class Base;
  int bq[$];
endclass

class C extends Base;
  int q[$];
  int d[];
  int f[3];
  int m[2][3];

  function int own();
    own = 0;
    foreach (this.q[i]) own += this.q[i];
    foreach (super.bq[i]) own += 100;
    foreach (this.m[i,j]) own += 1000;
  endfunction
endclass

module test;

  typedef struct packed {
    logic [3:0][7:0] b;
    logic [1:0] x;
  } st_t;

  sub u();
  C c;
  st_t st;
  int n;
  bit failed = 0;

  task check(input string what, input int expected);
    if (n !== expected) begin
      $display("FAILED: %s: got %0d, expected %0d", what, n, expected);
      failed = 1;
    end
    n = 0;
  endtask

  initial begin
    #1;
    c = new;
    c.q.push_back(4);
    c.q.push_back(5);
    c.bq.push_back(1);
    c.d = new[4];
    n = 0;

    foreach (c.q[i]) n += c.q[i];
    check("queue property", 9);
    foreach (c.d[i]) n += i;
    check("dynamic array property", 6);
    foreach (c.f[i]) n += i;
    check("static array property", 3);
    foreach (c.m[i,j]) n += 10 * i + j;
    check("two dimensional property", 36);
    n = c.own();
    check("this and super", 6109);
    foreach (st.b[i]) n += i;
    check("packed struct member", 6);
    foreach (u.a[i]) n += u.a[i];
    check("hierarchical array", 6);
    foreach (u.m[i,j]) n += 1;
    check("hierarchical two dimensional array", 6);
    foreach (u.g.z[i]) n += 1;
    check("hierarchical array in a generate block", 2);

    if (!failed) $display("PASSED");
  end

endmodule
