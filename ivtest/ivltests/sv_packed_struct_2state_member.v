// Check that a 2-state member of a 4-state packed structure reads as 2-state
// (IEEE 1800-2017 7.2.1): the x and z bits are converted to 0.

module test;
  typedef struct packed { bit [3:0] b; logic [3:0] l; } in_t;
  typedef struct packed { logic [3:0] l; bit [3:0] b; int i; in_t n; bit [1:0][3:0] p; } st_t;
  class C; st_t s; endclass
  C c; st_t s, arr[2]; wire [3:0] w = s.b; wire signed [31:0] wi = s.i; bit ok = 1; int k = 1; logic [3:0] v; string str;
  localparam st_t P = 'x; localparam [3:0] L = P.b;
  `define C(x, y) if ((x) !== (y)) begin ok = 0; $display("FAILED line %0d: %b", `__LINE__, x); end
  initial begin
    #1 `C(s.b, 4'b0) `C(s.l, 4'bx) `C(s.i, 0) `C(s.n.b, 4'b0) `C(s.n.l, 4'bx) `C(s.p[1], 4'b0) `C(s.n, 8'bxxxxxxxx)
    `C(w, 4'b0) `C(wi, 0) `C(arr[0].b, 4'b0) `C($isunknown(s.b), 1'b0) `C($isunknown(s.l), 1'b1) `C(L, 4'b0) `C(P.b, 4'b0) `C(P.l, 4'bx)
    s.b = 4'b1x0z; v = s.b; `C(v, 4'b1000) #1 `C(w, 4'b1000)
    $sformat(str, "%b %b %b %0d", s.b, s.l, arr[1].b, s.i); if (str != "1000 xxxx 0000 0") begin ok = 0; $display("FAILED %s", str); end
    if ($sscanf("5", "%d", s.b) != 1) ok = 0; `C(s.b, 4'd5)
    s.b += 1; `C(s.b, 4'd6) s.b[1] = 0; `C(s.b, 4'd4)
    if (s.i) ok = 0;
    `C(s.i == 0 ? 1 : 2, 1)
    c = new; c.s = 'x; v = c.s.b; `C(v, 4'b0) v = c.s.b[1]; `C(v, 4'b0) v = c.s.p[1]; `C(v, 4'b0)
    s = 'x; `C(s.b[1], 1'b0) case (s.b) 0: ; default: begin ok = 0; $display("FAILED case"); end endcase
    if (ok) $display("PASSED");
  end
endmodule
