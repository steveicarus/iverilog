// Check with-clause array methods on package-scope queues and dynamic arrays.

package pkg;
  int q[$];
  int d[] = '{4, 7, 2, 5, 7};
endpackage

module test;

  int r[$];
  int s;
  bit failed = 0;

  `define CHK(cond) \
    if (!(cond)) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  initial begin
    pkg::q.push_back(4);
    pkg::q.push_back(7);
    pkg::q.push_back(2);
    pkg::q.push_back(5);
    pkg::q.push_back(7);

    r = pkg::q.find() with (item > 3);
    `CHK(r.size == 4 && r[0] == 4 && r[1] == 7 && r[2] == 5 && r[3] == 7);
    r = pkg::q.find with (item > 3);
    `CHK(r.size == 4 && r[0] == 4 && r[3] == 7);
    r = pkg::q.find_index() with (item == 7);
    `CHK(r.size == 2 && r[0] == 1 && r[1] == 4);
    r = pkg::q.find_first() with (item > 3);
    `CHK(r.size == 1 && r[0] == 4);
    r = pkg::q.find_last() with (item < 3);
    `CHK(r.size == 1 && r[0] == 2);

    s = pkg::q.sum() with (item);
    `CHK(s == 25);
    s = pkg::q.product() with (item);
    `CHK(s == 4*7*2*5*7);
    s = pkg::q.and() with (item);
    `CHK(s == 0);
    s = pkg::q.or() with (item);
    `CHK(s == 7);
    s = pkg::q.xor() with (item);
    `CHK(s == (4 ^ 7 ^ 2 ^ 5 ^ 7));

    r = pkg::d.find() with (item > 3);
    `CHK(r.size == 4 && r[0] == 4 && r[1] == 7 && r[2] == 5 && r[3] == 7);
    r = pkg::d.find_index() with (item == 7);
    `CHK(r.size == 2 && r[0] == 1 && r[1] == 4);
    s = pkg::d.sum() with (item);
    `CHK(s == 25);

    if (!failed)
      $display("PASSED");
  end
endmodule
