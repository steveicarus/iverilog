// Check that the last defparam in the source text sets the parameter, also
// if the defparams are at different levels of the hierarchy.

module defp_leaf;
  parameter P = 0;
  parameter Q = 0;
  parameter R = 0;
endmodule
module child_early;
  defp_leaf l();
  defparam l.P = 1;
  defparam l.Q = 10;
  defparam l.Q = 11;
endmodule
module other;
  defp_leaf l();
endmodule
module test;
  child_early m();
  other n();
  child_late c();
  defparam m.l.P = 2;
  defparam n.l.R = 5;
  // The defparam in child_late comes later in this file, so it wins.
  defparam c.l.P = 9;
  genvar i;
  generate for (i = 0; i < 2; i = i + 1) begin : g
    child_late k();
  end endgenerate
  defparam g[0].k.l.P = 7;
  initial begin
    if (m.l.P !== 2 || m.l.Q !== 11 || n.l.R !== 5 || c.l.P !== 1 || g[0].k.l.P !== 1 || g[1].k.l.P !== 1)
      $display("FAILED %0d %0d %0d %0d %0d %0d", m.l.P, m.l.Q, n.l.R, c.l.P, g[0].k.l.P, g[1].k.l.P);
    else $display("PASSED");
  end
endmodule
module child_late;
  defp_leaf l();
  defparam l.P = 1;
endmodule
