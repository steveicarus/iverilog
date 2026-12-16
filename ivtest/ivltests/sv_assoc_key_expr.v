// Check associative array keys given by string expressions, and the
// num and size methods called without parentheses.

module test;
  int a[string];
  string s;
  bit failed = 0;

  initial begin
    s = "ab";
    a[$sformatf("k%0d", 7)] = 1;
    a[{s, "c"}] = 2;
    a[{"x", "y"}] = 3;
    a[s] = 4;

    if (a.num != 4 || a.size != 4) begin
      $display("FAILED: num %0d, size %0d", a.num, a.size);
      failed = 1;
    end
    if (a["k7"] != 1 || a["abc"] != 2 || a["xy"] != 3 || a["ab"] != 4) begin
      $display("FAILED: %0d %0d %0d %0d", a["k7"], a["abc"], a["xy"], a["ab"]);
      failed = 1;
    end
    if (!a.exists({s, "c"}) || a.exists({s, "d"})) begin
      $display("FAILED: exists");
      failed = 1;
    end

    if (!failed) $display("PASSED");
  end
endmodule
