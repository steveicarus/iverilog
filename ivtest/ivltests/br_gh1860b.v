// Regression test for GitHub issue #1860
// Write a bit or part select of a packed class property. The result must be
// the same as for a variable with the same type.

class C;
  logic [63:0] v;
  bit [7:4] hi;
  logic [0:7] rev;
  bit [2:0][1:0][3:0] multi;

  function void set_bit(int i);
    v[i] = 1'b1;
  endfunction

  function void set_byte(int i, logic [7:0] val);
    this.v[i +: 8] = val;
  endfunction
endclass

class Outer;
  C c;
endclass

module test;
  C obj;
  Outer outer;
  logic [63:0] v;
  bit [7:4] hi;
  logic [0:7] rev;
  bit [2:0][1:0][3:0] multi;
  logic [7:0] val;
  logic [2:0] a, b;
  int i;
  integer undef = 'bx;
  bit failed = 1'b0;

  task automatic check(int line);
    if (obj.v !== v || obj.hi !== hi || obj.rev !== rev
        || obj.multi !== multi || a !== b) begin
      $display("FAILED(%0d): i=%0d, got %h %b %b %h, expected %h %b %b %h",
               line, i, obj.v, obj.hi, obj.rev, obj.multi, v, hi, rev, multi);
      failed = 1'b1;
    end
  endtask

  task automatic copy(output logic [7:0] to, input logic [7:0] from);
    to = from;
  endtask

  `define write(sel) \
    val = val * 5 + 3; \
    obj.sel = val; sel = val; check(`__LINE__); \
    obj.sel += val; sel += val; check(`__LINE__); \
    obj.sel ^= val; sel ^= val; check(`__LINE__); \
    obj.sel++; sel++; check(`__LINE__);

  initial begin
    obj = new;
    outer = new;
    outer.c = obj;
    val = 8'h5a;
    v = 64'h0123_4567_89ab_cdef;
    hi = 4'b0110;
    rev = 8'b0100_1101;
    multi = 24'h123456;
    obj.v = v;
    obj.hi = hi;
    obj.rev = rev;
    obj.multi = multi;

    // Constant selects.
    `write(v[0])
    `write(v[63])
    `write(v[15:8])
    `write(v[8 +: 8])
    `write(v[15 -: 8])
    `write(v[63:0])
    `write(hi[5])
    `write(hi[6:5])
    `write(rev[1])
    `write(rev[4:7])
    `write(multi[1])
    `write(multi[1][0])
    `write(multi[2][0][3])
    `write(multi[2][0][2:1])

    // Variable selects, also of bits that are not in the vector.
    for (i = -9; i < 72; i = i + 1) begin
      `write(v[i])
      `write(v[i +: 8])
      `write(v[i -: 8])
      `write(hi[i])
      `write(hi[i +: 2])
      `write(rev[i])
      `write(rev[i +: 3])
      `write(rev[i -: 3])
      `write(multi[0][1][i])

      obj.set_bit(i); v[i] = 1'b1; check(`__LINE__);
      obj.set_byte(i, val); v[i +: 8] = val; check(`__LINE__);
      outer.c.v[i +: 2] = val; v[i +: 2] = val; check(`__LINE__);
      copy(obj.v[i +: 8], ~val); copy(v[i +: 8], ~val); check(`__LINE__);
      {obj.v[i +: 2], a, obj.hi[5:4]} = val; {v[i +: 2], b, hi[5:4]} = val;
      check(`__LINE__);
      obj.v[i +: 8] = #1 val; v[i +: 8] = val; check(`__LINE__);
    end

    // Selects that are not all in the vector, or are undefined.
    `write(v[64])
    `write(v[-1])
    `write(v[65:62])
    `write(hi[3])
    `write(rev[8])
    `write(v[undef])
    `write(v[undef +: 8])

    if (!failed) $display("PASSED");
  end
endmodule
