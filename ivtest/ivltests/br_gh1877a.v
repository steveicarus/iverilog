// GitHub issue #1877: Queues of packed structs. The members of an element can
// be read and written.

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %h, got %h", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  typedef struct packed {
    longint t;
    logic [1:0] v;
  } event_t;

  typedef struct packed {
    logic [7:0] a;
    logic signed [3:0] s;
  } inner_t;

  typedef struct packed {
    inner_t in;
    logic [1:0][3:0] vec;
  } outer_t;

  typedef struct packed {
    bit [3:0] x;
    bit [3:0] y;
  } bit_t;

  typedef bit_t [1:0] pair_t;

  event_t q[$];
  event_t copy[$];
  event_t e;
  outer_t o[$];
  bit_t b[$];
  bit_t max2[$:1];
  pair_t p[$];
  int idx[$];
  int i;
  longint sum;

  function automatic longint second(event_t arg[$]);
    return arg[1].t;
  endfunction

  task incr(inout logic [1:0] val);
    val = val + 1;
  endtask

  initial begin
    // The example of the issue
    q.push_back('{64'd1500, 2'b10});
    q.push_back('{64'd2500, 2'b01});
    `check(q[0].t, 64'd1500)
    `check(q[0].v, 2'b10)
    `check(q.size(), 2)
    void'(q.pop_front());
    `check(q[0].t, 64'd2500)
    `check(q[0].v, 2'b01)

    // Whole elements
    e = '{64'd3500, 2'b11};
    q.push_front(e);
    q.insert(1, '{64'd4500, 2'b00});
    `check(q.size, 3)
    `check(q[1], {64'd4500, 2'b00})
    copy = q;
    e = q.pop_back();
    `check(e.t, 64'd2500)
    e = copy[$];
    `check(e.v, 2'b01)
    `check(second(copy), 64'd4500)
    q = '{'{64'd1, 2'd1}, '{64'd2, 2'd2}, '{64'd3, 2'd3}};
    foreach (q[j]) sum += q[j].t;
    `check(sum, 64'd6)

    // Write the members
    i = 1;
    q[i].t = -64'd5;
    q[$].v = 2'b00;
    q[$-2].t += 10;
    q[0].v++;
    `check(q[0], {64'd11, 2'b10})
    `check(q[1], {-64'd5, 2'b10})
    `check(q[2], {64'd3, 2'b00})
    {q[0].v, q[1].v} = 4'b0111;
    incr(q[0].v);
    `check(q[0], {64'd11, 2'b10})
    `check(q[1], {-64'd5, 2'b11})
    `check(copy[0], {64'd3500, 2'b11})

    // Nested members, and selects of members
    o.push_back('{'{8'h12, -4'sd3}, 8'h45});
    `check(o[0].in, 12'h12d)
    `check(o[0].in.s < 0, 1'b1)
    `check(o[0].vec[1], 4'h4)
    `check(o[0].in.a[7:4], 4'h1)
    o[0].in.a[3:0] = 4'hf;
    o[0].vec[0] = 4'h6;
    o[0].vec[1][3] = 1'b1;
    `check(o[0], 20'h1fdc6)

    // Elements that are packed arrays of structs. The indices use a queue.
    p.push_back(16'h1234);
    p.push_back(16'h5678);
    idx = '{0, 1};
    `check(p[0][1].y, 4'h2)
    `check(p[idx[1]][idx[0]].x, 4'h7)
    p[idx[1]][idx[0]].x = 4'ha;
    p[idx[0]][idx[1]].y += 4'h3;
    `check(p[0], 16'h1534)
    `check(p[1], 16'h56a8)
    i = 2;
    p[0][i].x = 4'h0;
    `check(p[0], 16'h1534)

    // Elements that do not exist
    `check(q[7].v, 2'bxx)
    `check(b[0].x, 4'h0)
    b[0].x = 4'h5;
    `check(b.size(), 1)
    `check(b[0], 8'h50)
    b[1].y += 4'h2;
    `check(b[1], 8'h02)
    max2 = '{8'h12, 8'h34};
    max2[1].y = 4'h9;
    `check(max2[1], 8'h39)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
