// Check strings in constant functions.

package p;
  function automatic string rev(string s);
    string r;
    for (int i = s.len() - 1; i >= 0; i--) begin
      r = {r, "x"};
      r[r.len() - 1] = s[i];
    end
    return r;
  endfunction
endpackage

module test;
  import p::*;

  function automatic bit same(string x, string y); return x == y; endfunction
  function automatic bit differ(string x, string y); return x != y; endfunction
  function automatic int len(string x); return x.len(); endfunction
  function automatic byte char_at(string x, int i); return x[i]; endfunction

  function automatic int pick(string x);
    case (x)
      "ab": return 1;
      "abc": return 2;
      "": return 3;
      default: return 4;
    endcase
  endfunction

  // Variables without a value, an array, and a concatenation.
  function automatic string word(int n);
    string a[3];
    string e;
    a[1] = "one";
    a[2] = "three";
    return {a[0], a[n], e, "!"};
  endfunction

  function automatic int nested(int n); return pick(word(n)) * 10 + len(word(n)); endfunction
  function automatic string sel(bit c); return c ? "yes" : "no"; endfunction

  localparam bit S0 = same("abc", "acc");
  localparam bit S1 = same("abc", "abc");
  localparam bit S2 = same("abc", "bc");
  localparam bit S3 = same("", "");
  localparam bit S4 = same("", "a");
  localparam bit D0 = differ("abc", "acc");
  localparam bit D1 = differ("abc", "abcd");
  localparam int L0 = len("");
  localparam int L1 = len("abcd");
  localparam byte C0 = char_at("abc", 0);
  localparam byte C2 = char_at("abc", 2);
  localparam byte C3 = char_at("abc", 3);
  localparam int P1 = pick("ab");
  localparam int P2 = pick("abc");
  localparam int P3 = pick("");
  localparam int P4 = pick("bc");
  localparam int N1 = nested(1);
  localparam bit E0 = word(1) == "one!";
  localparam bit E1 = word(2) == "one!";
  localparam bit E2 = rev("abc\"\\") == "\\\"cba";
  localparam string R0 = {word(2), "?"};
  localparam R1 = rev("abc"); // The type is string.
  parameter string MODE = "fast";
  wire [len(MODE):0] bus;

  bit gen = 0;
  if (sel(1) == "yes" && sel(0) == "no") initial gen = 1;

  bit ok = 1;

  `define CHECK(x, y) \
    if ((x) !== (y)) begin \
      ok = 0; \
      $display("FAILED line %0d: %0d, expected %0d", `__LINE__, x, y); \
    end

  initial begin
    `CHECK(S0, 1'b0)
    `CHECK(S1, 1'b1)
    `CHECK(S2, 1'b0)
    `CHECK(S3, 1'b1)
    `CHECK(S4, 1'b0)
    `CHECK(D0, 1'b1)
    `CHECK(D1, 1'b1)
    `CHECK(L0, 0)
    `CHECK(L1, 4)
    `CHECK(C0, 8'h61)
    `CHECK(C2, 8'h63)
    `CHECK(C3, 8'h00)
    `CHECK(P1, 1)
    `CHECK(P2, 2)
    `CHECK(P3, 3)
    `CHECK(P4, 4)
    `CHECK(N1, 44)
    `CHECK(E0, 1'b1)
    `CHECK(E1, 1'b0)
    `CHECK(E2, 1'b1)
    `CHECK($bits(bus), 5)
    #1;
    `CHECK(gen, 1'b1)
    if (R0 != "three!?") begin
      ok = 0;
      $display("FAILED: %s", R0);
    end
    if (R1 != "cba" || R1.len() != 3) begin
      ok = 0;
      $display("FAILED: %s", R1);
    end
    if (ok) $display("PASSED");
  end
endmodule
