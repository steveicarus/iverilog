// Check that constants of a signed enum type can be used as the value of an
// unsigned parameter, and can be read from a parameter of a packed struct type.

module test;

  typedef enum {IDLE, RUN} state_t;
  typedef enum bit signed [3:0] {N = -2, Z = 0} n_t;
  typedef enum bit [2:0] {A, B} u_t;

  typedef struct packed {
    n_t n;
    logic [3:0] x;
  } s_t;

  localparam [31:0] P1 = RUN;
  localparam [3:0] P2 = N;
  localparam [3:0] P3 = n_t'(0);
  localparam [3:0] P4 = P2 + 1;
  localparam signed P5 = B;
  localparam s_t P6 = '{N, 4'd1};
  localparam s_t P7 [1:0] = '{'{N, 4'd1}, '{Z, 4'd2}};

  logic failed;
  n_t n;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d). got %0d, expected %0d", `__LINE__, val, exp); \
      failed = 1'b1; \
    end

  initial begin
    failed = 1'b0;

    `check(P1, 32'd1)
    `check(P2, 4'd14)
    `check(P3, 4'd0)
    `check(P4, 4'd15)
    `check(P5, 1)

    // The parameter is unsigned
    `check(P2 > 4'd1, 1'b1)

    // The member is signed and keeps its enum type
    n = P6.n;
    `check(n, N)
    `check(P6.n + 1, -1)
    n = P7[1].n;
    `check(n, N)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
