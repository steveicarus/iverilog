// Check nonblocking assignments to a whole fixed-size unpacked array, from
// another array and from an assignment pattern (issue #1993).

module test;

logic [7:0] m [2], n [2];
logic [7:0] up [0:2], dn [2:0];
real        r [2], s [2];
logic [3:0] g [2][2], h [2][2];
logic [3:0] gm [1:0][0:2], hm [0:1][2:0];
logic       clk = 0;
integer     d = 3, k = 2;

reg failed = 0;

task check(input [63:0] got, input [63:0] exp, input [8*24-1:0] what);
  if (got !== exp) begin
    $display("FAILED: %0s = %h, expected %h", what, got, exp);
    failed = 1;
  end
endtask

initial begin
  n[0] = 8'd1; n[1] = 8'd2;
  m <= n;
  #1 check({m[0], m[1]}, {8'd1, 8'd2}, "array");

  m <= '{default: '0};
  #1 check({m[0], m[1]}, 16'd0, "default pattern");

  // Both right-hand sides are read before either array is updated.
  m[0] = 8'd3; m[1] = 8'd4;
  m <= n; n <= m;
  #1 check({m[0], m[1], n[0], n[1]}, {8'd1, 8'd2, 8'd3, 8'd4}, "swap");

  // Elements correspond left to right, whatever the index direction.
  up[0] = 8'd10; up[1] = 8'd11; up[2] = 8'd12;
  dn <= up;
  #1 check({dn[2], dn[1], dn[0]}, {8'd10, 8'd11, 8'd12}, "reversed range");

  m <= #5 '{8'd7, 8'd8};
  #4 check({m[0], m[1]}, {8'd1, 8'd2}, "before delay");
  #2 check({m[0], m[1]}, {8'd7, 8'd8}, "after delay");

  m <= #(d) n;
  #2 check({m[0], m[1]}, {8'd7, 8'd8}, "before delay expr");
  #2 check({m[0], m[1]}, {8'd3, 8'd4}, "after delay expr");

  m <= @(posedge clk) '{8'd5, 8'd6};
  #1 check({m[0], m[1]}, {8'd3, 8'd4}, "before event");
  clk = 1;
  #1 check({m[0], m[1]}, {8'd5, 8'd6}, "after event");

  // A repeat count waits for that many events before the update.
  clk = 0;
  m <= repeat (k) @(posedge clk) n;
  #1 clk = 1; #1 clk = 0;
  #1 check({m[0], m[1]}, {8'd5, 8'd6}, "before repeat");
  clk = 1;
  #1 check({m[0], m[1]}, {8'd3, 8'd4}, "after repeat");

  s[0] = 1.5; s[1] = 2.5;
  r <= s;
  #1 if (r[0] != 1.5 || r[1] != 2.5) begin
    $display("FAILED: real array = %f %f", r[0], r[1]);
    failed = 1;
  end
  r <= '{3.25, 4.75};
  #1 if (r[0] != 3.25 || r[1] != 4.75) begin
    $display("FAILED: real pattern = %f %f", r[0], r[1]);
    failed = 1;
  end

  h[0][0] = 4'd1; h[0][1] = 4'd2; h[1][0] = 4'd3; h[1][1] = 4'd4;
  g <= h;
  #1 check({g[0][0], g[0][1], g[1][0], g[1][1]}, 16'h1234, "2-D array");
  g <= '{'{4'd5, 4'd6}, '{4'd7, 4'd8}};
  #1 check({g[0][0], g[0][1], g[1][0], g[1][1]}, 16'h5678, "2-D pattern");

  // Mixed index directions in two dimensions.
  hm[0][2] = 4'h1; hm[0][1] = 4'h2; hm[0][0] = 4'h3;
  hm[1][2] = 4'h4; hm[1][1] = 4'h5; hm[1][0] = 4'h6;
  gm <= hm;
  #1 check({gm[1][0], gm[1][1], gm[1][2], gm[0][0], gm[0][1], gm[0][2]},
           24'h123456, "2-D mixed directions");

  // Each element is sized to the element width.
  m <= '{4'hF, 12'hABC};
  #1 check({m[0], m[1]}, 16'h0fbc, "element width");

  if (!failed)
    $display("PASSED");
end

endmodule
