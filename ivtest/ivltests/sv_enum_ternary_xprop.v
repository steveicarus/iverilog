// Check the value and the warnings of a conditional operator whose arms are
// of the same 4-state enum type when the condition is x or z. The arms are
// blended bit by bit: bits where they agree keep their value, the others
// become x. A 4-state condition gives a compile time warning and a run time
// warning when it is x or z, unless both arms are the same. A 2-state
// condition gives no warning. Division, modulus and power can give x from
// 2-state operands, so they are 4-state conditions. The warnings are off by
// default; the test enables them with -Wenum-conditional.

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if (val !== exp) begin \
      $display("FAILED(%0d). '%s' expected %b, got %b", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end

  typedef enum logic [3:0] {
    IDLE = 4'b0000,
    ACT  = 4'b0101,
    DONE = 4'b0110,
    BACK = 4'b1111
  } state_t;

  state_t state;
  state_t state_nb;
  state_t state_same;
  state_t state_cont;
  state_t state_var;
  logic cond;
  logic cond2;
  bit bit_cond;
  bit [3:0] num;
  bit [3:0] den;

  assign state_cont = cond ? DONE : ACT;

  initial begin
    num = 4'd5;
    den = 4'd0;
    state_var = BACK;

    cond = 1'bx;
    state = cond ? DONE : ACT;
    `check(state, 4'b01xx);
    $display("blocking x:    %b", state);
    state_nb <= cond ? DONE : ACT;
    #1;
    `check(state_nb, 4'b01xx);
    $display("nonblocking x: %b", state_nb);
    `check(state_cont, 4'b01xx);
    $display("continuous x:  %b", state_cont);

    cond = 1'b1;
    #1;
    `check(state_cont, DONE);

    cond = 1'bz;
    state = cond ? IDLE : BACK;
    `check(state, 4'bxxxx);
    $display("blocking z:    %b", state);
    state_nb <= cond ? DONE : ACT;
    #1;
    `check(state_nb, 4'b01xx);
    $display("nonblocking z: %b", state_nb);
    `check(state_cont, 4'b01xx);
    $display("continuous z:  %b", state_cont);

    // Nested conditionals: each 4-state condition gets its own warning.
    cond = 1'b0;
    cond2 = 1'bx;
    state = cond ? IDLE : cond2 ? DONE : ACT;
    `check(state, 4'b01xx);

    // Both arms the same: no warning, the value is kept.
    cond = 1'bx;
    state_same = cond ? DONE : DONE;
    `check(state_same, DONE);
    state_same = cond ? state_var : state_var;
    `check(state_same, BACK);

    // A 2-state condition cannot be x or z: no warning.
    bit_cond = 1'b1;
    state = bit_cond ? DONE : ACT;
    `check(state, DONE);

    // A case equality is 2-state: no warning.
    state = (cond === 1'b1) ? DONE : ACT;
    `check(state, ACT);

    // Division, modulus and zero to a negative power give x from 2-state
    // operands.
    state = (num / den) ? DONE : ACT;
    `check(state, 4'b01xx);
    state = (num % den) ? DONE : ACT;
    `check(state, 4'b01xx);
    state = (den ** -1) ? DONE : ACT;
    `check(state, 4'b01xx);

    // An if/else statement treats an x condition as false.
    if (cond) state = DONE;
    else state = ACT;
    `check(state, ACT);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
