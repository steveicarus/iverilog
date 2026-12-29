class item;
  int v;
  function new(int x);
    v = x;
  endfunction
endclass

module test;
  item qc[$], dc[];
  item c;
  bit signed [31:0] q[$], d[];
  logic [2:0] q4[$], d4[];
  real qr[$], dr[];
  string qs[$], ds[];
  real r0, r1;
  string s0, s1;
  int n;

  initial begin
    q = {11, 22, 33};
    d = q;
    q[2] = 99;
    n = 4;
    d = new[n](d);
    if (d.size() != 4 || d[0] != 11 || d[1] != 22 || d[2] != 33 || d[3] != 0)
      $fatal(1, "copy or resize of whole queue");

    d = q[1:2];
    d = new[n](d);
    if (d.size() != 4 || d[0] != 22 || d[1] != 99 || d[2] != 0)
      $fatal(1, "copy or resize of queue slice");

    n = 2;
    d = new[n](q);
    if (d.size() != 2 || d[0] != 11 || d[1] != 22)
      $fatal(1, "truncating queue initializer");

    q.delete();
    d = q;
    if (d.size() != 0)
      $fatal(1, "empty queue assignment");

    q4 = {3'b1xz};
    d4 = q4;
    if (d4.size() != 1 || d4[0] !== 3'b1xz)
      $fatal(1, "four-state queue assignment");

    qr = {1.25, 2.5};
    dr = qr;
    r0 = dr[0];
    r1 = dr[1];
    if (dr.size() != 2 || r0 != 1.25 || r1 != 2.5)
      $fatal(1, "real queue assignment");

    qs = {"first", "second"};
    ds = qs;
    s0 = ds[0];
    s1 = ds[1];
    if (ds.size() != 2 || s0 != "first" || s1 != "second")
      $fatal(1, "string queue assignment");

    c = new(5);
    qc.push_back(c);
    qc.push_back(null);
    dc = qc;
    qc[0] = new(7);
    c = dc[0];
    if (dc.size() != 2 || c == null || c.v != 5 || dc[1] != null)
      $fatal(1, "class handle queue assignment");

    $display("PASSED");
  end
endmodule
