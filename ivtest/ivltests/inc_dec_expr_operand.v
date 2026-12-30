// Check the operand of the ++ and -- operators when they are used in an
// expression. It can be an element of a dynamic array or queue, a part of a
// vector, and it can have less bits than the expression.

module test;
  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): %s = %0d, expected %0d", `__LINE__, `"val`", \
               val, exp); \
      failed = 1'b1; \
    end

  typedef struct packed {
    logic [3:0] hi;
    logic [3:0] lo;
  } pair_t;

  class C;
    byte value = 5;
    real r = 1.5;
  endclass

  int res;
  real rres;
  int i;
  logic [3:0] x_index = 4'bx;

  // Vectors that have less bits than the result
  logic [3:0] u4;
  logic signed [3:0] s4;
  byte b;
  C c;

  // Dynamic arrays and queues
  int dar[];
  byte dar8[];
  real rdar[];
  int queue[$];
  logic [7:0] queue8[$];
  real rqueue[$];
  int assoc[int];
  int assoc_str[string];

  // Parts of vectors
  logic [15:0] vec;
  logic [7:0] arr8[2:1];
  logic [0:7] vec_up;
  logic [1:0][7:0] packed_arr;
  pair_t pair;

  function automatic logic [7:0] f_result(int n);
    int x;
    f_result = 8'h2f;
    x = f_result[3:0]++;
    `check(x, 15)
    x = f_result++;
    `check(x, 32)
  endfunction

  initial begin
    // The operand wraps around at its own width, and the result has the
    // value that the operand had, or got.
    u4 = 15;
    res = u4++;
    `check(res, 15)
    `check(u4, 0)
    res = --u4;
    `check(res, 15)
    `check(u4, 15)
    res = ++u4;
    `check(res, 0)
    s4 = 0;
    res = s4--;
    `check(res, 0)
    `check(s4, -4'sd1)
    res = --s4;
    `check(res, -2)
    s4 = 7;
    res = ++s4 + 1;
    `check(res, -7)
    b = 127;
    res = b++ + 1000;
    `check(res, 1127)
    `check(b, -8'sd128)
    u4 = 1;
    res = u4++ ? 5 : 6;
    `check(res, 5)
    `check(u4, 2)
    c = new;
    res = c.value++;
    `check(res, 5)
    `check(c.value, 8'd6)
    rres = c.r--;
    `check(rres == 1.5, 1'b1)
    `check(c.r == 0.5, 1'b1)

    // Dynamic arrays and queues
    dar = '{1, 2, 3};
    i = 2;
    res = dar[1]++;
    `check(res, 2)
    `check(dar[1], 3)
    res = ++dar[i];
    `check(res, 4)
    `check(dar[2], 4)
    dar8 = '{8'd127, 8'd1};
    res = dar8[0]++;
    `check(res, 127)
    `check(dar8[0], -8'sd128)
    rdar = '{1.5, 2.5};
    rres = rdar[1]--;
    `check(rres == 2.5, 1'b1)
    `check(rdar[1] == 1.5, 1'b1)
    queue = '{1, 2, 3};
    res = queue[1]--;
    `check(res, 2)
    `check(queue[1], 1)
    res = queue[$]++;
    `check(res, 3)
    `check(queue[2], 4)
    `check(queue.size(), 3)
    queue8 = '{8'd0, 8'd1};
    res = --queue8[0];
    `check(res, 255)
    rqueue = '{1.5, 2.5};
    rres = ++rqueue[0];
    `check(rres == 2.5, 1'b1)
    `check(rqueue[0] == 2.5, 1'b1)

    // Associative arrays. A new entry is made with the default value.
    assoc[7] = 3;
    res = assoc[7]++;
    `check(res, 3)
    `check(assoc[7], 4)
    res = ++assoc[8];
    `check(res, 1)
    `check(assoc[8], 1)
    res = assoc_str["a"]--;
    `check(res, 0)
    res = assoc_str["a"];
    `check(res, -1)

    // The index is evaluated only once.
    i = 0;
    res = dar[i++]++;
    `check(res, 1)
    `check(dar[0], 2)
    `check(dar[1], 3)
    `check(i, 1)
    res = queue[i--]++;
    `check(res, 1)
    `check(queue[1], 2)
    `check(i, 0)
    rres = rqueue[i++]--;
    `check(rqueue[0] == 1.5, 1'b1)
    `check(i, 1)
    i = 0;
    vec = 16'h1234;
    res = vec[(i++) * 4 +: 4]++;
    `check(res, 4)
    `check(vec, 16'h1235)
    `check(i, 1)

    // Nothing is written if the index is undefined.
    res = vec[x_index]++;
    `check(vec, 16'h1235)
    arr8[1] = 8'h12;
    arr8[2] = 8'h34;
    res = arr8[x_index][3:0]++;
    res = arr8[1][x_index]++;
    `check(arr8[1], 8'h12)
    `check(arr8[2], 8'h34)

    // Parts of vectors
    vec = 16'h12ff;
    res = vec[7:0]++;
    `check(res, 255)
    `check(vec, 16'h1200)
    res = vec[12]++;
    `check(res, 1)
    `check(vec, 16'h0200)
    i = 8;
    res = ++vec[i +: 4];
    `check(res, 3)
    `check(vec, 16'h0300)
    res = vec[i-1 -: 4]--;
    `check(res, 0)
    `check(vec, 16'h03f0)
    vec_up = 8'h1f;
    res = vec_up[4:7]++;
    `check(res, 15)
    `check(vec_up, 8'h10)
    packed_arr = 16'h01ff;
    res = packed_arr[0]++;
    `check(res, 255)
    `check(packed_arr, 16'h0100)
    pair = 8'h1f;
    res = pair.lo++;
    `check(res, 15)
    res = pair.hi--;
    `check(res, 1)
    `check(pair, 8'h00)
    arr8[1] = 8'h1f;
    i = 1;
    res = arr8[i][3:0]++;
    `check(res, 15)
    `check(arr8[1], 8'h10)
    `check(arr8[2], 8'h34)

    // The return value of a function
    `check(f_result(1), 8'h21)

    if (!failed) $display("PASSED");
  end

endmodule
