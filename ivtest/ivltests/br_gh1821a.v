// GitHub issue #1821: A parameter of an interface can be used in a constant
// expression when the interface is connected to a port of the module.

package pkg;
  typedef struct packed {
    logic [3:0] hi;
    logic [3:0] lo;
  } pair_t;
endpackage

interface bus_if #(
  parameter int BYTES = 16,
  parameter pkg::pair_t PAIR = 8'h35
) (
  input logic clk
);
  typedef enum logic [2:0] {IDLE = 3'd3, RUN = 3'd5} state_t;
  logic [8*BYTES-1:0] data;
  modport s(input clk, input data);
endinterface

module child #(
  parameter int N = 0
) (
  output int value
);
  assign value = N;
endmodule

// A parameter is not listed in the modport, but it can still be used.
module sink (
  bus_if.s s
);
  localparam int W = 8 * s.BYTES;
  localparam logic [3:0] HI = s.PAIR.hi;
  localparam logic [2:0] RUN = s.RUN;

  function automatic int scale(input int k);
    return k * s.BYTES;
  endfunction
  localparam int SCALED = scale(3);

  logic [W-1:0] q;
  int gen_if = 0;
  int gen_case = 0;
  int gen_loop[8];
  int value;

  always_ff @(posedge s.clk) q <= s.data;

  child #(.N(s.BYTES + 1)) i_child (.value(value));

  if (s.BYTES == 4) begin : g_if
    initial gen_if = 1;
  end else begin : g_if
    initial gen_if = 2;
  end

  case (s.BYTES)
    4: initial gen_case = 4;
    default: initial gen_case = 1;
  endcase

  for (genvar i = 0; i < s.BYTES; i++) begin : g_loop
    initial gen_loop[i] = 1;
  end
endmodule

// The port can be connected to a port of the outer module.
module middle (
  bus_if s
);
  sink i_sink (.s(s));
endmodule

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %0d, got %0d", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  logic clk = 1'b0;

  bus_if #(.BYTES(2)) bus (.clk(clk));

  sink i_sink (.s(bus));
  middle i_middle (.s(bus));

  // The parameters of the modules use the final value.
  defparam bus.BYTES = 4;

  assign bus.data = 32'h12345678;

  initial begin
    #1 clk = 1'b1;
    #1;
    `check(i_sink.W, 32)
    `check(i_sink.HI, 4'd3)
    `check(i_sink.RUN, 3'd5)
    `check(i_sink.SCALED, 12)
    `check(i_sink.q, 32'h12345678)
    `check(i_sink.value, 5)
    `check(i_sink.gen_if, 1)
    `check(i_sink.gen_case, 4)
    `check(i_sink.gen_loop[3], 1)
    `check(i_sink.gen_loop[4], 0)

    `check(i_middle.i_sink.W, 32)
    `check(i_middle.i_sink.q, 32'h12345678)
    `check(i_middle.i_sink.value, 5)
    `check(i_middle.i_sink.gen_if, 1)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
