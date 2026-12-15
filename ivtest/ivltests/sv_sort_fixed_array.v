// Ordering methods for fixed-size unpacked arrays.

module test;

  int ia[4];
  int one[1];
  logic [7:0] ua[4];
  logic signed [7:0] s8[4];
  real ra[3];
  string xs[3];
  integer i;
  reg [15:0] seen;
  bit failed = 0;

  `define CHK(cond) \
    if ((cond) !== 1'b1) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  initial begin
    ia = '{4, 1, 3, 2};
    ia.sort();
    `CHK(ia[0] == 1 && ia[1] == 2 && ia[2] == 3 && ia[3] == 4);
    ia.rsort();
    `CHK(ia[0] == 4 && ia[1] == 3 && ia[2] == 2 && ia[3] == 1);

    ia = '{4, 1, 3, 2};
    ia.reverse();
    `CHK(ia[0] == 2 && ia[1] == 3 && ia[2] == 1 && ia[3] == 4);

    ia = '{1, 2, 3, 4};
    ia.shuffle();
    seen = 0;
    for (i = 0; i < 4; i = i + 1)
      seen[ia[i]] = 1'b1;
    `CHK(seen == 16'b0000_0000_0001_1110);

    one = '{7};
    one.sort();
    one.reverse();
    `CHK(one[0] == 7);

    s8 = '{8'sd4, -8'sd1, 8'sd3, -8'sd2};
    s8.sort();
    `CHK(s8[0] == -2 && s8[1] == -1 && s8[2] == 3 && s8[3] == 4);
    s8.rsort();
    `CHK(s8[0] == 4 && s8[1] == 3 && s8[2] == -1 && s8[3] == -2);

    ua = '{8'd200, 8'd3, 8'd128, 8'd7};
    ua.sort();
    `CHK(ua[0] == 3 && ua[1] == 7 && ua[2] == 128 && ua[3] == 200);

    ra = '{3.5, 1.25, 2.0};
    ra.sort();
    `CHK(ra[0] == 1.25 && ra[1] == 2.0 && ra[2] == 3.5);
    ra.rsort();
    `CHK(ra[0] == 3.5 && ra[1] == 2.0 && ra[2] == 1.25);

    xs = '{"pear", "apple", "orange"};
    xs.sort();
    `CHK(xs[0] == "apple" && xs[1] == "orange" && xs[2] == "pear");
    xs.rsort();
    `CHK(xs[0] == "pear" && xs[1] == "orange" && xs[2] == "apple");

    ia = '{21, 13, 32, 13};
    ia.sort with (item % 10);
    `CHK(ia[0] == 21 && ia[1] == 32 && ia[2] == 13 && ia[3] == 13);

    ia = '{21, 13, 32, 13};
    ia.sort(k) with (k % 10);
    `CHK(ia[0] == 21 && ia[1] == 32 && ia[2] == 13 && ia[3] == 13);

    ia = '{2, 9, 4, 5};
    ia.rsort(index) with (index);
    `CHK(ia[0] == 9 && ia[1] == 5 && ia[2] == 4 && ia[3] == 2);

    ia = '{4, 1, 2, 5};
    ia.sort with (1.0 / item);
    `CHK(ia[0] == 5 && ia[1] == 4 && ia[2] == 2 && ia[3] == 1);

    ra = '{2.9, 1.1, 3.5};
    ra.sort with ($rtoi(item));
    `CHK(ra[0] == 1.1 && ra[1] == 2.9 && ra[2] == 3.5);

    xs = '{"bbb", "a", "cc"};
    xs.sort with (item.len());
    `CHK(xs[0] == "a" && xs[1] == "cc" && xs[2] == "bbb");

    if (!failed)
      $display("PASSED");
  end

endmodule
