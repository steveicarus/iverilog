// Check the array query functions on selects: bit, part and slice selects of a
// vector and elements of a queue or a dynamic array. These crashed the
// compiler if the select had no type or no packed dimensions.

module test;

  bit failed;

  `define check(expr, exp) \
    if ((expr) !== (exp)) begin \
      $display("FAILED(%0d): %s is %0d, expected %0d", `__LINE__, \
               `"expr`", expr, exp); \
      failed = 1'b1; \
    end

  logic [7:0] v;
  logic [2:0][0:5] m;
  logic [1:0][3:0][0:5] m3;
  int i = 1;
  integer r;

  string sq[$];
  string sd[];
  real rq[$];
  int iq[$];
  logic [3:0][7:0] pq[$];

  localparam integer PART_SIZE = $size(v[3:0]);

  initial begin
    // The size of a single bit is not checked, only that this compiles.
    r = $size(v[2]);
    r = $size(v[i]);

    // Part selects.
    `check($size(v[6:3]), 4)
    `check($size(v[i+:2]), 2)
    `check($left(v[6:3]), 3)
    `check($right(v[6:3]), 0)
    `check($high(v[6:3]), 3)
    `check($low(v[6:3]), 0)
    `check($increment(v[6:3]), 1)
    `check(PART_SIZE, 4)

    // Slices of a multi-dimensional vector keep their inner dimensions.
    `check($size(m[1]), 6)
    `check($size(m[i]), 6)
    `check($left(m[1]), 0)
    `check($right(m[1]), 5)
    `check($increment(m[1]), -1)
    `check($size(m[1][2:3]), 2)
    `check($size(m3[1]), 4)
    `check($size(m3[i], 2), 6)
    `check($size(m3[1][2]), 6)

    // A dimension that does not exist is unknown.
    `check($size(m[1], 2), 'x)

    // Elements of queues and dynamic arrays.
    sq.push_back("abcde");
    sq.push_back("");
    sd = new[2];
    sd[1] = "abcdef";
    rq.push_back(1.5);
    iq.push_back(1);
    pq.push_back(1);

    `check($size(sq[0]), 5)
    `check($size(sq[i]), 0)
    `check($size(sd[1]), 6)
    `check($size(sd[0]), 0)
    `check($size(rq[0]), 'x)
    `check($size(iq[0]), 32)
    `check($size(iq[0], 2), 'x)
    `check($size(pq[0]), 4)
    `check($size(pq[0], 2), 8)
    `check($size(pq[0], 3), 'x)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
