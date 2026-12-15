// Check that a conditional operator whose arms are both of the same enum
// type can be assigned to a variable of that enum type without a cast, also
// when the condition is 4-state and the enum has a 4-state base type.

package pkg;
  typedef enum logic [1:0] { P_A, P_B, P_C } pkg_enum_t;
endpackage

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if (val !== exp) begin \
      $display("FAILED(%0d). '%s' expected %b, got %b", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end

  typedef enum logic [2:0] { IDLE, ACT, DONE, BACK } state_t;
  typedef enum bit [1:0] { B_A, B_B } bit_enum_t;

  typedef struct packed {
    state_t state;
    logic [3:0] data;
  } descr_t;

  state_t state;
  state_t state_nb;
  state_t state_var;
  state_t state_cont;
  descr_t descr;
  pkg::pkg_enum_t pkg_value;
  bit_enum_t bit_value;
  logic cond;
  logic cond2;
  logic [3:0] count;
  bit bit_cond;

  assign state_cont = cond ? IDLE : (cond2 | count[0]) ? ACT : descr.state;

  initial begin
    cond = 1'b1;
    cond2 = 1'b0;
    count = 4'd0;
    descr.state = BACK;
    descr.data = 4'd0;

    state = cond ? DONE : ACT;
    `check(state, DONE);
    state = !cond ? DONE : ACT;
    `check(state, ACT);

    state_nb <= cond ? ACT : DONE;
    #1;
    `check(state_nb, ACT);

    if (cond) state = (~|count) ? BACK : IDLE;
    `check(state, BACK);

    state_var = DONE;
    state = cond ? state_var : IDLE;
    `check(state, DONE);
    state = cond ? descr.state : state_var;
    `check(state, BACK);

    state = cond ? (cond2 ? IDLE : ACT) : DONE;
    `check(state, ACT);
    state = !cond ? IDLE : (cond2 ? DONE : descr.state);
    `check(state, BACK);

    `check(state_cont, IDLE);
    cond = 1'b0;
    #1;
    `check(state_cont, BACK);
    count = 4'd1;
    #1;
    `check(state_cont, ACT);

    pkg_value = cond ? pkg::P_A : pkg::P_C;
    `check(pkg_value, pkg::P_C);

    bit_cond = 1'b1;
    bit_value = bit_cond ? B_B : B_A;
    `check(bit_value, B_B);

    // An ambiguous condition blends the two arms.
    cond = 1'bx;
    state = cond ? DONE : ACT;
    `check(state, 3'b0xx);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
