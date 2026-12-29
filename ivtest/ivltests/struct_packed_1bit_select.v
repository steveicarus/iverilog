// Regression test for issue #2221: reading a member of an element of a
// packed array of one-bit packed structs/unions must apply the declared
// range of the array to the index, even when the range is not [n:0].

module test;

typedef struct packed { logic f; } s_t;
typedef union packed { logic f; } u_t;

s_t [3:1] a;
s_t [0:2] b;
s_t [2:0] c;
u_t [3:1] u;
wire w;
assign w = a[1].f;
int i;
bit failed = 0;

initial begin
  a = 3'b001; b = 3'b001; c = 3'b001; u = 3'b001;
  if ({a[3].f, a[2].f, a[1].f} !== 3'b001) failed = 1;
  if ({b[0].f, b[1].f, b[2].f} !== 3'b001) failed = 1;
  if ({c[2].f, c[1].f, c[0].f} !== 3'b001) failed = 1;
  if ({u[3].f, u[2].f, u[1].f} !== 3'b001) failed = 1;

  // Walk the set bit through every position so that swapping two
  // elements cannot go undetected.
  a = 3'b010; b = 3'b010; c = 3'b010; u = 3'b010;
  if ({a[3].f, a[2].f, a[1].f} !== 3'b010) failed = 1;
  if ({b[0].f, b[1].f, b[2].f} !== 3'b010) failed = 1;
  if ({c[2].f, c[1].f, c[0].f} !== 3'b010) failed = 1;
  if ({u[3].f, u[2].f, u[1].f} !== 3'b010) failed = 1;
  a = 3'b100; b = 3'b100; c = 3'b100; u = 3'b100;
  if ({a[3].f, a[2].f, a[1].f} !== 3'b100) failed = 1;
  if ({b[0].f, b[1].f, b[2].f} !== 3'b100) failed = 1;
  if ({c[2].f, c[1].f, c[0].f} !== 3'b100) failed = 1;
  if ({u[3].f, u[2].f, u[1].f} !== 3'b100) failed = 1;

  // A variable index must be normalized the same way.
  a = 3'b001; b = 3'b001; c = 3'b001;
  #1 if (w !== 1'b1) failed = 1;
  for (i = 1; i <= 3; i++) begin
    if (a[i].f !== (i == 1)) failed = 1;
  end
  for (i = 0; i <= 2; i++) begin
    if (b[i].f !== (i == 2)) failed = 1;
    if (c[i].f !== (i == 0)) failed = 1;
  end

  // An out-of-range variable index reads x, not a neighbouring bit.
  i = 0;
  if (a[i].f !== 1'bx) failed = 1;
  i = 4;
  if (a[i].f !== 1'bx) failed = 1;
  i = 3;
  if (b[i].f !== 1'bx) failed = 1;
  i = -1;
  if (c[i].f !== 1'bx) failed = 1;
  if (a[0].f !== 1'bx) failed = 1;

  if (failed)
    $display("FAILED");
  else
    $display("PASSED");
end

endmodule
