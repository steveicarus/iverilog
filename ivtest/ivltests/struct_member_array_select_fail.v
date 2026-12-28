// Check the errors for selects of a packed array that is a member of a packed
// struct.

module test;

  typedef struct packed {
    logic [3:0] hi;
    logic [3:0] lo;
  } pair_t;

  typedef struct packed {
    pair_t [2:0] p;
    pair_t [1:0][2:0] m;
    logic [7:0] v;
  } struct_t;

  struct_t s;
  logic [15:0] r;

  initial begin
    // The select is not a struct
    s.p.hi = 4'h0;
    r = s.p.hi;
    s.p[1:0].hi = 4'h0;
    r = s.p[1:0].hi;
    s.m[1].hi = 4'h0;
    r = s.m[1].hi;
    s.v.hi = 4'h0;
    r = s.v.hi;

    // Only some of the elements exist
    s.p[3:2] = 16'h0000;
    r = s.p[3:2];
    s.p[0 -: 2] = 16'h0000;
    r = s.p[0 -: 2];

    $display("FAILED");
  end

endmodule
