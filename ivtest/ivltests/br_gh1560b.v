// GitHub issue #1560: Check the errors for the members of a class property
// that is a packed struct.

module test;

  typedef struct packed {
    logic [7:0] x;
    logic [7:0] y;
  } point_t;

  class C;
    point_t pt;
    point_t [1:0] pa;
    point_t ua[2];
    static point_t sp;
    static point_t sa[2];
  endclass

  C c;
  logic [7:0] v;
  integer i;

  initial begin
    // There is no such member
    c.pt.z = 1;
    v = c.pt.z;
    c.sp.z = 1;
    v = c.sp.z;

    // The member is not a struct
    c.pt.x.y = 1;
    v = c.pt.x.y;

    // An array needs an index
    c.pa.x = 1;
    v = c.pa.x;
    v = c.ua.x;
    c.sa.x = 1;
    v = c.sa.x;

    // The index does not select a struct
    c.pa[1:0].x = 1;
    v = c.pa[1:0].x;
    c.pt[1].x = 1;
    v = c.pt[1].x;
    c.sp[1].x = 1;

    // Not supported
    c.pt.x[i] = 1;
    v = c.pt.x[i];
    c.pt.y[9:6] = 1;
    v = c.pt.y[9:6];
    c.ua[1].x = 1;

    $display("FAILED");
  end

endmodule
