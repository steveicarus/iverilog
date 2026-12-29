// GitHub issue #1877: Check the errors for members of the elements of queues
// and dynamic arrays of packed structs.

module test;

  typedef struct packed {
    logic [7:0] a;
    logic [7:0] b;
  } elem_t;

  elem_t q[$];
  elem_t c[$];
  elem_t d[];
  logic [7:0] x;

  // Elements can not be used in a continuous assignment.
  assign c[0].a = 8'd1;

  initial begin
    x = q[0].c;       // There is no member c
    q[0].c = 8'd1;
    x = q.a;          // There is no index
    q.a = 8'd1;
    x = q[0:1].a;     // More than one element
    q[0:1].a = 8'd1;
    x = d[$].a;       // Not a queue
    d[$].a = 8'd1;
    x = q[1.5].a;     // Not an integral index
    q[1.5].a = 8'd1;
    q[0].a <= 8'd1;   // Only blocking assignments
    $display("FAILED");
  end

endmodule
