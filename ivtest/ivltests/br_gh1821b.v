// GitHub issue #1821: Check constant expressions with interface instances that
// are elements of an array, or that are in a generate block. These are made
// after the parameters of the other modules are evaluated for the first time.

interface bus_if #(
  parameter int W = 8
);
  logic [W-1:0] data;
endinterface

module child #(
  parameter int N = 0
) (
  output int value
);
  assign value = N;
endmodule

module sink #(
  parameter int EXTRA = 0
) (
  bus_if s
);
  localparam int N = s.W + EXTRA;
  localparam int B = $bits(s.data);
  int gen = 0;
  int value;

  child #(.N(s.W)) i_child (.value(value));

  if (s.W == 12) begin
    initial gen = 1;
  end
endmodule

module sink_array (
  bus_if s[2]
);
  localparam int N = s[0].W;
  localparam int B = $bits(s[1].data);

  sink i_sink (.s(s[1]));
endmodule

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %0d, got %0d", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  bus_if #(.W(12)) bus[2]();

  sink i_element (.s(bus[1]));
  sink_array i_array (.s(bus));
  sink #(.EXTRA(1)) i_instances[1:0] (.s(bus[0]));

  for (genvar i = 0; i < 2; i++) begin : g_loop
    sink #(.EXTRA(i)) i_sink (.s(bus[i]));
  end

  if (1) begin : g_block
    bus_if #(.W(20)) bus();
    sink i_sink (.s(bus));
  end

  initial begin
    #1;
    `check(i_element.N, 12)
    `check(i_element.B, 12)
    `check(i_element.gen, 1)
    `check(i_element.value, 12)

    `check(i_array.N, 12)
    `check(i_array.B, 12)
    `check(i_array.i_sink.N, 12)
    `check(i_array.i_sink.gen, 1)

    `check(i_instances[0].N, 13)
    `check(i_instances[1].B, 12)

    `check(g_loop[0].i_sink.N, 12)
    `check(g_loop[1].i_sink.N, 13)
    `check(g_loop[1].i_sink.B, 12)
    `check(g_loop[1].i_sink.gen, 1)

    `check(g_block.i_sink.N, 20)
    `check(g_block.i_sink.B, 20)
    `check(g_block.i_sink.gen, 0)
    `check(g_block.i_sink.value, 20)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
