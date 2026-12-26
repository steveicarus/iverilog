// Check assignment patterns and unpacked array concatenations that can not
// be assigned to an associative array. A pattern without keys and a
// concatenation are errors (IEEE 1800-2017 7.9.11 and 10.10). A pattern
// with keys or a default is legal but not supported. A typed pattern of a
// different type and new[] are errors (7.9.9).

class store;
  static int saa[int];
endclass

module test;
  typedef int a_t[int];
  typedef int q_t[$];
  typedef int d_t[];
  typedef int u_t[2];
  typedef struct packed {int a, b;} s_t;
  int aa[int];
  int ab[int] = '{1, 2};
  int as[string];
  int cnt;
  function automatic int num(int m[int]);
    return m.num();
  endfunction
  initial begin
    aa = '{5, 6, 7};
    aa = '{2{1}};
    store::saa = '{5, 6};
    cnt = num('{1, 2});
    aa = {5, 6};
    aa = {2{5}};
    store::saa = {5};
    cnt = num({1, 2});
    aa = '{1:5, 2:6};
    aa = '{default:3};
    aa = '{1:5, default:3};
    as = '{"a":5, "b":6};
    aa = a_t'{1, 2};
    aa = q_t'{1, 2};
    aa = d_t'{1, 2};
    aa = u_t'{1, 2};
    store::saa = u_t'{1, 2};
    cnt = num(u_t'{1, 2});
    aa = s_t'{1, 2};
    aa = new[3];
    store::saa = new[3];
    aa <= '{1, 2};
    aa <= {1, 2};
  end
endmodule
