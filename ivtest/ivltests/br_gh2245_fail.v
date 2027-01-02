// GitHub issue #2245: Check that it is an error if a continuous assignment to
// a member of a packed array of structs does not select a single struct.

module test;

  typedef struct packed {
    logic [7:0] h;
    logic [7:0] f;
  } pair_t;

  wire pair_t [1:0] v;
  wire pair_t [1:0] w[2];

  assign v.f = 8'h5a;
  assign w[1].f = 8'h5a;
  assign w[1][1][0].f = 8'h5a;

endmodule
