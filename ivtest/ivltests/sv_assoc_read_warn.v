// Check that reading a nonexistent associative array entry, or using an
// index with x or z bits, gives a warning (IEEE1800-2017 7.8.6), and that
// exists(), delete() and a read-modify-write of a new entry do not.

module test;
  int a[int];
  logic [31:0] k;
  int v;

  initial begin
    a[1] = 1;
    v = a[2];
    k = 32'bx;
    v = a[k];
    v = a.exists(3);
    a.delete(4);
    a[5]++;
    a[6] += 2;
    $display("%0d %0d %0d", a.num(), a[5], a[6]);
  end
endmodule
