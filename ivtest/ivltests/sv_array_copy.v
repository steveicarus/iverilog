// Check assignments of whole arrays. The vlog95 target must translate these
// to assignments of the elements.

module test;
  reg [7:0] a[1:0], b[1:0], c[0:1], d[5:4], one[0:0], two[0:0];
  int m[2:1][0:2], n[0:1][2:0];
  reg clk = 0;
  integer k;
  reg ok = 1;

  task check(input integer line, input [7:0] b1, b0, c0, c1);
    if (b[1] !== b1 || b[0] !== b0 || c[0] !== c0 || c[1] !== c1) begin
      ok = 0;
      $display("FAILED %0d: %0d %0d %0d %0d", line, b[1], b[0], c[0], c[1]);
    end
  endtask

  initial begin
    a[1] = 11;
    a[0] = 10;
    b = a;
    c = a; // The ranges have opposite directions.
    d = c;
    check(1, 11, 10, 11, 10);
    if (d[5] !== 11 || d[4] !== 10) begin
      ok = 0;
      $display("FAILED d: %0d %0d", d[5], d[4]);
    end

    for (k = 0; k < 6; k = k + 1) m[2 - k/3][k%3] = k;
    n = m;
    if (n[0][2] !== 0 || n[0][0] !== 2 || n[1][2] !== 3 || n[1][0] !== 5) begin
      ok = 0;
      $display("FAILED n: %0d %0d %0d %0d", n[0][2], n[0][0], n[1][2], n[1][0]);
    end

    one[0] = 9;
    two = one;
    if (two[0] !== 9) begin
      ok = 0;
      $display("FAILED two: %0d", two[0]);
    end

    b <= '{8'd1, 8'd2};
    check(2, 11, 10, 11, 10);
    #1 check(3, 1, 2, 11, 10);
    c <= #2 '{8'd3, 8'd4};
    #1 check(4, 1, 2, 11, 10);
    #2 check(5, 1, 2, 3, 4);
    b <= @(posedge clk) a;
    a[0] = 0;
    #1 check(6, 1, 2, 3, 4);
    clk = 1;
    #1 check(7, 11, 10, 3, 4);
    if (k == 6) c = b;
    else c = a;
    check(8, 11, 10, 11, 10);
    b = '{8'd7, 8'd8};
    check(9, 7, 8, 11, 10);

    if (ok) $display("PASSED");
  end
endmodule
