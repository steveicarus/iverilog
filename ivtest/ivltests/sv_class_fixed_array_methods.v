// Reduction and ordering methods for non-static fixed-size unpacked array
// properties.

module test;

  bit failed = 0;

  `define CHK(cond) \
    if ((cond) !== 1'b1) begin \
      $display("FAILED line %0d", `__LINE__); \
      failed = 1; \
    end

  class C;
    int a[4];
    int r[3:0];
    int n[-1:-4];
    int p[5:6];
    int one[1];
    logic [4:0] lw[4];
    logic signed [7:0] s8[4];
    bit signed [11:0] s12[4];
    byte bb[4];
    logic [7:0] u[4];
    logic signed [7:0] ds[3:0];
    real ra[3];
    string xs[4];

    function int sum_a();
      return a.sum();
    endfunction

    function int sum_this_a();
      return this.a.sum();
    endfunction

    function int sum_a_with_index();
      return a.sum with (index);
    endfunction

    function void sort_a();
      a.sort();
    endfunction

    function void sort_this_a();
      this.a.sort();
    endfunction
  endclass

  class D extends C;
  endclass

  C c;
  D d;
  int y;
  logic [4:0] lsum;
  reg [7:0] seen;
  int i;

  initial begin
    c = new;
    d = new;

    c.a[0]=4; c.a[1]=1; c.a[2]=3; c.a[3]=2;
    `CHK(c.sum_a() == 10);
    `CHK(c.sum_this_a() == 10);
    `CHK(c.sum_a_with_index() == 6);
    c.sort_a();
    `CHK(c.a[0] == 1 && c.a[1] == 2 && c.a[2] == 3 && c.a[3] == 4);
    c.a[0]=4; c.a[1]=1; c.a[2]=3; c.a[3]=2;
    c.sort_this_a();
    `CHK(c.a[0] == 1 && c.a[1] == 2 && c.a[2] == 3 && c.a[3] == 4);

    d.a[0]=4; d.a[1]=1; d.a[2]=3; d.a[3]=2;
    `CHK(d.a.sum() == 10);
    d.a.sort();
    `CHK(d.a[0] == 1 && d.a[1] == 2 && d.a[2] == 3 && d.a[3] == 4);

    c.a[0]=4; c.a[1]=1; c.a[2]=3; c.a[3]=2;
    `CHK(c.a.sum() == 10);
    `CHK(c.a.product() == 24);
    `CHK(c.a.and() == 0);
    `CHK(c.a.or() == 7);
    `CHK(c.a.xor() == 4);
    `CHK(c.a.sum with (item) == 10);
    `CHK(c.a.product with (item) == 24);
    `CHK(c.a.and with (item) == 0);
    `CHK(c.a.or with (item) == 7);
    `CHK(c.a.xor with (item) == 4);
    `CHK(c.a.sum with (item + 1) == 14);
    `CHK(c.a.product with (item + 1) == 120);
    `CHK(c.a.sum with (item * 2) == 20);
    `CHK(c.a.xor with (item + 4) == 12);
    `CHK(c.a.sum with (item > 2) == 0);
    `CHK($bits(c.a.sum with (item > 2)) == 1);
    `CHK(c.a.sum with (item * 0.5) == 5.0);

    c.a[0]=1; c.a[1]=2; c.a[2]=3; c.a[3]=4;
    begin : check_shadow
      int index;
      index = 10;
      `CHK(c.a.sum with (item * index) == 100);
    end
    `CHK(c.a.sum with (item * index) == 20);
    `CHK(c.a.sum with (item * item.index) == 20);
    `CHK(c.a.sum with (item * item.index()) == 20);

    c.r[3]=1; c.r[2]=2; c.r[1]=3; c.r[0]=4;
    `CHK(c.r.sum with (index) == 6);
    `CHK(c.r.sum with (item * 10 + index) == 106);
    `CHK(c.r.sum with (item * item.index) == 10);
    c.n[-1]=1; c.n[-2]=2; c.n[-3]=3; c.n[-4]=4;
    `CHK(c.n.sum with (index) == -10);
    `CHK(c.n.sum with (item * 10 + index) == 90);
    c.p[5]=1; c.p[6]=2;
    `CHK(c.p.sum with (index) == 11);
    `CHK(c.p.sum with (item * 10 + index) == 41);
    `CHK(c.p.sum with (item * item.index) == 17);

    c.lw[0]=5'd1; c.lw[1]=5'd31; c.lw[2]=5'd5; c.lw[3]=5'd9;
    `CHK(c.lw.sum() == 14);
    `CHK($bits(c.lw.sum()) == 5);
    lsum = c.lw.sum();
    `CHK(lsum[3:2] == 2'b11 && lsum[1] == 1'b1);
    `CHK(c.lw.product() == 19);
    `CHK(c.lw.and() == 1);
    `CHK(c.lw.or() == 31);
    `CHK(c.lw.xor() == 18);
    `CHK(c.lw.sum with (item + 5'd3) == 26);

    c.s8[0]=-8'sd2; c.s8[1]=8'sd3; c.s8[2]=-8'sd4; c.s8[3]=8'sd5;
    `CHK(c.s8.sum() == 2);
    `CHK(c.s8.product() == 120);
    `CHK(c.s8.sum with (item * 2) == 4);
    `CHK(c.s8.product with (item + 1) == 72);

    c.bb[0]=8'd100; c.bb[1]=8'd100; c.bb[2]=8'd100; c.bb[3]=8'd100;
    `CHK(c.bb.sum() == -112);
    `CHK(c.bb.product() == 0);
    y = c.bb.sum with (int'(item));
    `CHK(y == 400);
    `CHK($bits(c.bb.sum with (int'(item))) == 32);
    `CHK((c.bb.sum with (-int'(item))) < 0);

    c.s12[0]=-12'sd5; c.s12[1]=12'sd2;
    c.s12[2]=-12'sd1; c.s12[3]=12'sd9;
    `CHK(c.s12.sum() == 5);
    `CHK(c.s12.product() == 90);

    c.ra[0]=1.5; c.ra[1]=-2.5; c.ra[2]=4.0;
    `CHK(c.ra.sum() == 3.0);
    `CHK(c.ra.product() == -15.0);
    `CHK(c.ra.sum with (item * 2.0) == 6.0);
    `CHK(c.ra.product with (item + 1.0) == -18.75);

    c.a[0]=4; c.a[1]=1; c.a[2]=3; c.a[3]=2;
    c.a.sort();
    `CHK(c.a[0] == 1 && c.a[1] == 2 && c.a[2] == 3 && c.a[3] == 4);
    c.a.rsort();
    `CHK(c.a[0] == 4 && c.a[1] == 3 && c.a[2] == 2 && c.a[3] == 1);
    c.a[0]=4; c.a[1]=1; c.a[2]=3; c.a[3]=2;
    c.a.reverse();
    `CHK(c.a[0] == 2 && c.a[1] == 3 && c.a[2] == 1 && c.a[3] == 4);
    c.a[0]=1; c.a[1]=2; c.a[2]=3; c.a[3]=4;
    c.a.shuffle();
    seen = 0;
    for (i = 0; i < 4; i = i + 1)
      seen[c.a[i]] = 1'b1;
    `CHK(seen == 8'b0001_1110);

    c.a[0]=21; c.a[1]=13; c.a[2]=32; c.a[3]=13;
    c.a.sort with (item % 10);
    `CHK(c.a[0] == 21 && c.a[1] == 32 && c.a[2] == 13 && c.a[3] == 13);
    c.a[0]=4; c.a[1]=1; c.a[2]=3; c.a[3]=2;
    c.a.sort(k) with (k);
    `CHK(c.a[0] == 1 && c.a[1] == 2 && c.a[2] == 3 && c.a[3] == 4);
    c.a[0]=4; c.a[1]=1; c.a[2]=3; c.a[3]=2;
    c.a.rsort(k) with (k);
    `CHK(c.a[0] == 4 && c.a[1] == 3 && c.a[2] == 2 && c.a[3] == 1);

    c.r[3]=4; c.r[2]=1; c.r[1]=3; c.r[0]=2;
    c.r.sort();
    `CHK(c.r[3] == 1 && c.r[2] == 2 && c.r[1] == 3 && c.r[0] == 4);
    c.r[3]=4; c.r[2]=1; c.r[1]=3; c.r[0]=2;
    c.r.rsort();
    `CHK(c.r[3] == 4 && c.r[2] == 3 && c.r[1] == 2 && c.r[0] == 1);
    c.r[3]=4; c.r[2]=1; c.r[1]=3; c.r[0]=2;
    c.r.reverse();
    `CHK(c.r[3] == 2 && c.r[2] == 3 && c.r[1] == 1 && c.r[0] == 4);
    c.r[3]=4; c.r[2]=1; c.r[1]=3; c.r[0]=2;
    c.r.sort with (-item);
    `CHK(c.r[3] == 4 && c.r[2] == 3 && c.r[1] == 2 && c.r[0] == 1);
    c.r[3]=4; c.r[2]=1; c.r[1]=3; c.r[0]=2;
    c.r.rsort with (-item);
    `CHK(c.r[3] == 1 && c.r[2] == 2 && c.r[1] == 3 && c.r[0] == 4);
    c.r[3]=4; c.r[2]=1; c.r[1]=3; c.r[0]=2;
    c.r.sort(k) with (k);
    `CHK(c.r[3] == 1 && c.r[2] == 2 && c.r[1] == 3 && c.r[0] == 4);
    c.r[3]=4; c.r[2]=1; c.r[1]=3; c.r[0]=2;
    c.r.rsort(k) with (k);
    `CHK(c.r[3] == 4 && c.r[2] == 3 && c.r[1] == 2 && c.r[0] == 1);

    c.n[-1]=4; c.n[-2]=1; c.n[-3]=3; c.n[-4]=2;
    c.n.sort();
    `CHK(c.n[-1] == 1 && c.n[-2] == 2 && c.n[-3] == 3 && c.n[-4] == 4);
    c.n[-1]=4; c.n[-2]=1; c.n[-3]=3; c.n[-4]=2;
    c.n.rsort();
    `CHK(c.n[-1] == 4 && c.n[-2] == 3 && c.n[-3] == 2 && c.n[-4] == 1);
    c.p[5]=2; c.p[6]=1;
    c.p.sort();
    `CHK(c.p[5] == 1 && c.p[6] == 2);

    c.one[0]=7;
    c.one.sort();
    c.one.rsort();
    c.one.reverse();
    c.one.shuffle();
    `CHK(c.one[0] == 7);

    c.u[0]=8'd200; c.u[1]=8'd3; c.u[2]=8'd128; c.u[3]=8'd7;
    c.u.sort();
    `CHK(c.u[0] == 3 && c.u[1] == 7 && c.u[2] == 128 && c.u[3] == 200);

    c.s8[0]=4; c.s8[1]=-1; c.s8[2]=-2; c.s8[3]=3;
    c.s8.sort();
    `CHK(c.s8[0] == -2 && c.s8[1] == -1 && c.s8[2] == 3 && c.s8[3] == 4);
    c.s8.rsort();
    `CHK(c.s8[0] == 4 && c.s8[1] == 3 && c.s8[2] == -1 && c.s8[3] == -2);

    c.ds[3]=4; c.ds[2]=-1; c.ds[1]=-2; c.ds[0]=3;
    c.ds.sort();
    `CHK(c.ds[3] == -2 && c.ds[2] == -1 &&
         c.ds[1] == 3 && c.ds[0] == 4);
    c.ds[3]=4; c.ds[2]=-1; c.ds[1]=-2; c.ds[0]=3;
    c.ds.rsort();
    `CHK(c.ds[3] == 4 && c.ds[2] == 3 &&
         c.ds[1] == -1 && c.ds[0] == -2);

    c.ra[0]=3.5; c.ra[1]=1.25; c.ra[2]=2.0;
    c.ra.sort();
    `CHK(c.ra[0] == 1.25 && c.ra[1] == 2.0 && c.ra[2] == 3.5);
    c.ra.rsort();
    `CHK(c.ra[0] == 3.5 && c.ra[1] == 2.0 && c.ra[2] == 1.25);
    c.ra.sort with (-item);
    `CHK(c.ra[0] == 3.5 && c.ra[1] == 2.0 && c.ra[2] == 1.25);

    c.xs[0]="pear"; c.xs[1]="a"; c.xs[2]="cc"; c.xs[3]="bbb";
    c.xs.sort();
    `CHK(c.xs[0] == "a" && c.xs[1] == "bbb" &&
         c.xs[2] == "cc" && c.xs[3] == "pear");
    c.xs.rsort();
    `CHK(c.xs[0] == "pear" && c.xs[1] == "cc" &&
         c.xs[2] == "bbb" && c.xs[3] == "a");
    c.xs[0]="pear"; c.xs[1]="a"; c.xs[2]="cc"; c.xs[3]="bbb";
    c.xs.sort with (item.len());
    `CHK(c.xs[0] == "a" && c.xs[1] == "cc" &&
         c.xs[2] == "bbb" && c.xs[3] == "pear");
    c.xs.rsort with (item.len());
    `CHK(c.xs[0] == "pear" && c.xs[1] == "bbb" &&
         c.xs[2] == "cc" && c.xs[3] == "a");
    c.xs[0]="pear"; c.xs[1]="a"; c.xs[2]="cc"; c.xs[3]="bbb";
    c.xs.sort with (item);
    `CHK(c.xs[0] == "a" && c.xs[1] == "bbb" &&
         c.xs[2] == "cc" && c.xs[3] == "pear");

    if (!failed)
      $display("PASSED");
  end

endmodule
