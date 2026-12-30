// Check ++ and -- as an expression on an element of a dynamic array, queue or
// associative array.

module test;
  int d[], q[$], y, n = 0; byte bd[], by; logic [3:0] ly; logic [3:0] lq[$]; real rd[], x; int as[string]; bit ok = 1;
  function automatic int idx(); n++; return 1; endfunction
  `define C(x) if (!(x)) begin ok = 0; $display("FAILED line %0d: ", `__LINE__); end
  initial begin
    d = new[3]; d[1] = 5; q = '{10, 20, 30};
    y = d[1]++; `C(y == 5 && d[1] == 6 && d[0] == 0 && d[2] == 0)
    y = ++d[1]; `C(y == 7 && d[1] == 7)
    y = q[2]--; `C(y == 30 && q[2] == 29 && q.size() == 3)
    y = --q[0]; `C(y == 9 && q[0] == 9)
    y = d[idx()]++; `C(n == 1 && y == 7 && d[1] == 8)
    bd = new[2]; bd[1] = 127; by = ++bd[1]; `C(by == -128 && bd[1] == -128)
    by = bd[0]--; `C(by == 0 && bd[0] == -1)
    lq = '{4'hf}; ly = lq[0]++; `C(ly == 15 && lq[0] == 0)
    rd = new[2]; rd[1] = 1.5; x = rd[1]++; `C(x == 1.5 && rd[1] == 2.5) x = --rd[1]; `C(x == 1.5 && rd[1] == 1.5)
    d[2]++; `C(d[2] == 1)
    y = 1; d[0] = q[y]++ + q[y]++; `C(d[0] == 41 && q[1] == 22)
    as["a"] = 3; y = as["a"]++; `C(y == 3 && as["a"] == 4)
    if (ok) $display("PASSED");
  end
endmodule
