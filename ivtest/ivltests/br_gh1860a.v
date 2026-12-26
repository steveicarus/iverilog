// Regression test for GitHub issue #1860
// Read a bit or part select of a packed class property. The result must be
// the same as for a variable with the same type.

class C;
  logic [63:0] v;
  bit [7:4] hi;
  logic [0:7] rev;
  bit [2:0][1:0][3:0] multi;

  function logic [7:0] get_byte(int i);
    return v[i +: 8];
  endfunction

  function logic [3:0] get_low();
    return this.v[3:0];
  endfunction
endclass

module test;
  C obj;
  logic [63:0] v = 64'h0123_4567_89ab_cdef;
  bit [7:4] hi = 4'b0110;
  logic [0:7] rev = 8'b0100_1101;
  bit [2:0][1:0][3:0] multi = 24'h123456;
  int i;
  bit failed = 1'b0;

  `define check(sel) \
    if ($bits(obj.sel) != $bits(sel) || obj.sel !== sel) begin \
      $display("FAILED(%0d): i=%0d, got %b, expected %b", `__LINE__, i, \
               obj.sel, sel); \
      failed = 1'b1; \
    end

  initial begin
    obj = new;
    obj.v = v;
    obj.hi = hi;
    obj.rev = rev;
    obj.multi = multi;

    if (obj.get_byte(8) !== 8'hcd || obj.get_low() !== 4'hf) begin
      $display("FAILED: get_byte(8)=%h, get_low()=%h", obj.get_byte(8),
               obj.get_low());
      failed = 1'b1;
    end

    // Constant selects.
    `check(v[0])
    `check(v[63])
    `check(v[15:8])
    `check(v[63:0])
    `check(v[8 +: 8])
    `check(v[15 -: 8])
    `check(hi[5])
    `check(hi[6:5])
    `check(rev[1])
    `check(rev[4:7])
    `check(rev[4 +: 3])
    `check(multi[1])
    `check(multi[2:1])
    `check(multi[1][0])
    `check(multi[2][0][3])
    `check(multi[2][0][2:1])

    // Variable selects, also of bits that are not in the vector.
    for (i = -9; i < 72; i = i + 1) begin
      `check(v[i])
      `check(v[i +: 8])
      `check(v[i -: 8])
      `check(hi[i])
      `check(hi[i +: 2])
      `check(rev[i])
      `check(rev[i +: 3])
      `check(rev[i -: 3])
      `check(multi[i])
      `check(multi[1][i])
      `check(multi[0][1][i])
    end

    // Constant selects that are not all in the vector, or are undefined.
    `check(v[64])
    `check(v[-1])
    `check(v[65:62])
    `check(v[1'bx])
    `check(hi[3])
    `check(rev[8])
    `check(multi[0][1][4])

    if (!failed) $display("PASSED");
  end
endmodule
