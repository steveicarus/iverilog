// Check static const and qualified const class properties (issue #1987).

module test;

  class C;
    static const int k = 5;
    static const string s = "5";
    local static const int lk = 7;
    protected static const int pk = 9;
    local const static int lks = 11;
    protected const static int pks = 13;

    function int sum_internal();
      return lk + pk + lks + pks;
    endfunction
  endclass

  C c = new;

  initial begin
    if (c.k !== 5 || c.s != "5" || c.sum_internal() !== 40) begin
      $display("FAILED: k=%0d s=%s sum=%0d", c.k, c.s, c.sum_internal());
      $finish;
    end
    $display("PASSED");
  end

endmodule
