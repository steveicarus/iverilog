// Check that an assignment operator can be used in an expression
// (IEEE 1800-2017 11.3.6), including compound operators, width and
// type conversion to the l-value, class properties, function return
// variables, automatic variables and constant functions.

module top;
  int a, b, c, n;
  logic [7:0] x8; logic [3:0] y4; byte sb; bit [7:0] u8;
  real r, s; shortint q;
  typedef enum {RED, GREEN, BLUE} color_t;
  color_t col;
  int fails = 0;
  function int f(int v); return v; endfunction
  function int g(int v); g = 0; if ((g = v + 1) > 3) g = g * 2; endfunction
  function automatic int cf(int v); int t; t = (v = v * 2) + v; return t; endfunction
  localparam int CP = cf(3);
  class C; int p; real rp; endclass
  C o;
  task automatic t1(output int res); int loc; res = (loc = 7) + loc; endtask
  initial begin
    b = 5;
    a = (c = b) + 1;           if (a !== 6 || c !== 5) begin $display("FAIL 1 %0d %0d", a, c); fails++; end
    a = 1; b = (a += 4) * 2;   if (a !== 5 || b !== 10) begin $display("FAIL 2 %0d %0d", a, b); fails++; end
    a = 1; b = (a <<= 3);      if (a !== 8 || b !== 8) begin $display("FAIL 3"); fails++; end
    a = 6; b = (a |= 1);       if (a !== 7 || b !== 7) begin $display("FAIL 4"); fails++; end
    a = (b = (c = 9));         if (a !== 9 || b !== 9 || c !== 9) begin $display("FAIL 5"); fails++; end
    n = 0; c = 3; while ((c = c - 1) != 0) n++; if (n !== 2) begin $display("FAIL 6 %0d", n); fails++; end
    x8 = 8'hff; y4 = 0; x8 = (y4 = x8); if (x8 !== 8'h0f || y4 !== 4'hf) begin $display("FAIL 7 %h %h", x8, y4); fails++; end
    sb = 0; a = (sb = -3);    if (a !== -3) begin $display("FAIL 8 %0d", a); fails++; end
    u8 = 0; a = (u8 = 8'hff) + 1; if (a !== 256) begin $display("FAIL 9 %0d", a); fails++; end
    u8 = (u8 = 'x);           if (u8 !== 0) begin $display("FAIL 10 %b", u8); fails++; end
    r = 0; s = (r = 2.5) * 2;  if (r != 2.5 || s != 5.0) begin $display("FAIL 11 %f %f", r, s); fails++; end
    r = 1.5; s = (r *= 2.0);   if (r != 3.0 || s != 3.0) begin $display("FAIL 12"); fails++; end
    a = (r = 7.0) + 1;         if (a !== 8) begin $display("FAIL 13 %0d", a); fails++; end
    q = 0; r = 2.6; a = (q = r); if (q !== 3 || a !== 3) begin $display("FAIL 14 %0d %0d", q, a); fails++; end
    if (g(5) !== 12) begin $display("FAIL 15 %0d", g(5)); fails++; end
    if (CP !== 12) begin $display("FAIL 16 %0d", CP); fails++; end
    o = new; a = (o.p = 11) + 1; if (o.p !== 11 || a !== 12) begin $display("FAIL 17 %0d %0d", o.p, a); fails++; end
    s = (o.rp = 1.25);        if (o.rp != 1.25 || s != 1.25) begin $display("FAIL 18"); fails++; end
    t1(a);                    if (a !== 14) begin $display("FAIL 19 %0d", a); fails++; end
    a = 0; if ((a = f(4)) == 4) b = 1; else b = 0; if (b !== 1 || a !== 4) begin $display("FAIL 20"); fails++; end
    x8 = 0; a = ((x8 = 8'd200) + 8'd100); if (a !== 300) begin $display("FAIL 21 %0d", a); fails++; end
    x8 = 0; y4 = ((x8 = 8'h3c)); if (y4 !== 4'hc || x8 !== 8'h3c) begin $display("FAIL 22"); fails++; end
    col = (col = BLUE);       if (col !== BLUE) begin $display("FAIL 23"); fails++; end
    r = (a = 3) * 0.5;        if (r != 1.5 || a !== 3) begin $display("FAIL 24"); fails++; end
    if (fails == 0) $display("PASSED");
  end
endmodule