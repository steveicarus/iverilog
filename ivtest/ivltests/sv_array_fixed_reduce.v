// Reduction methods for fixed-size unpacked arrays.

module test;

  int ia[4];
  int one[1];
  bit [3:0] nb[4];
  logic [4:0] lw[4];
  logic signed [7:0] s8[3];
  byte bb[4];
  bit signed [11:0] s12[4];
  real ra[3];
  int y;
  bit failed = 0;

  `define CHK(cond) \
    if ((cond) !== 1'b1) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  initial begin
    ia = '{4, 1, 3, 2};
    `CHK(ia.sum() == 10);
    `CHK(ia.product() == 24);
    `CHK(ia.and() == 0);
    `CHK(ia.or() == 7);
    `CHK(ia.xor() == 4);

    `CHK(ia.sum == 10);
    `CHK(ia.product == 24);
    `CHK(ia.and == 0);
    `CHK(ia.or == 7);
    `CHK(ia.xor == 4);

    `CHK(ia.sum with (item * 2) == 20);
    `CHK(ia.product with (item + 1) == 120);
    `CHK(ia.xor with (item + 4) == 12);
    `CHK(ia.sum() with (item + index) == 16);
    `CHK($bits(ia.sum with (item > 2)) == 1);
    `CHK(ia.sum with (item > 2) == 0);
    `CHK(ia.sum with (item * 0.5) == 5.0);

    begin : check_index
      int asc[5:7], desc[7:5];
      int index;
      asc = '{1, 2, 3};
      desc = '{1, 2, 3};
      index = 10;
      `CHK(asc.sum with (item * index) == 60);
      `CHK(asc.sum with (item * item.index) == 38);
      `CHK(desc.sum with (item * item.index()) == 34);
    end

    nb = '{4'b1101, 4'b1110, 4'b1011, 4'b0111};
    `CHK(nb.sum() == 13);
    `CHK(nb.product() == 14);
    `CHK(nb.and() == 0);
    `CHK(nb.or() == 15);
    `CHK(nb.xor() == 15);

    lw = '{5'd1, 5'd31, 5'd5, 5'd9};
    `CHK(lw.sum() == 14);
    `CHK($bits(lw.sum) == 5);
    `CHK(lw.sum[3:2] == 2'b11);
    `CHK(lw.sum[1] == 1'b1);
    `CHK(lw.product() == 19);
    `CHK(lw.and() == 1);
    `CHK(lw.or() == 31);
    `CHK(lw.xor() == 18);
    `CHK(lw.sum with (item + 5'd3) == 26);

    s8 = '{-8'sd4, 8'sd5, -8'sd6};
    `CHK(s8.sum() == -5);
    `CHK(s8.product() == 120);
    `CHK(s8.sum with (item * 2) == -10);
    `CHK(s8.product with (item + 1) == 90);

    bb = '{8'd100, 8'd100, 8'd100, 8'd100};
    `CHK(bb.sum() == -112);
    `CHK(bb.product() == 0);
    y = bb.sum with (int'(item));
    `CHK(y == 400);
    `CHK($bits(bb.sum with (int'(item))) == 32);
    `CHK((bb.sum with (-int'(item))) < 0);

    s12 = '{-12'sd5, 12'sd2, -12'sd1, 12'sd9};
    `CHK(s12.sum() == 5);
    `CHK(s12.product() == 90);

    ra = '{1.5, -2.5, 4.0};
    `CHK(ra.sum() == 3.0);
    `CHK(ra.product() == -15.0);
    `CHK(ra.sum with (item * 2.0) == 6.0);
    `CHK(ra.product with (item + 1.0) == -18.75);

    one = '{7};
    `CHK(one.sum() == 7);
    `CHK(one.product() == 7);
    `CHK(one.and() == 7);
    `CHK(one.or() == 7);
    `CHK(one.xor() == 7);

    if (!failed)
      $display("PASSED");
  end

endmodule
