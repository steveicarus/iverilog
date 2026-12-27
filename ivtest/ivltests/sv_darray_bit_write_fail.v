module test;
  int d[];
  int q[$];

  initial begin
    d = new[2];
    q = '{0};
    d[1][0] = 1;
    q[0][0] = 1;
  end
endmodule
