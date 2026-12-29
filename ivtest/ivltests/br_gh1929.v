// GitHub issue #1929: The size of an interface member can be used in a
// constant expression when the interface is connected to a port of the module.

interface bus_if #(
  parameter int W = 8
) (
  input logic [W:0] in
);
  logic [W-1:0] data;
  logic [3:0] words[5];
  modport s(input data, input in, input words);
endinterface

module sink (
  bus_if.s s
);
  localparam int W = $bits(s.data);
  localparam int IN = $bits(s.in);
  localparam int LEFT = $left(s.data);
  localparam int WORDS = $size(s.words);

  logic [W-1:0] copy;
  int gen = 0;

  assign copy = s.data;

  if ($bits(s.data) == 16) begin
    initial gen = 1;
  end
endmodule

module outer (
  bus_if s
);
  localparam int W = $bits(s.data);

  if (1) begin : g_block
    sink i_sink (.*);
  end
endmodule

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): `%s`, expected %0d, got %0d", `__LINE__, \
	       `"val`", (exp), (val)); \
      failed = 1'b1; \
    end

  logic [16:0] in;

  // This instance is not connected, but it has the same name as the port.
  bus_if #(.W(9)) s (.in(10'd0));
  bus_if #(.W(16)) bus (.in(in));

  sink i_sink (bus);
  outer i_outer (.s(bus));

  assign bus.data = 16'h1234;

  initial begin
    #1;
    `check(i_sink.W, 16)
    `check(i_sink.IN, 17)
    `check(i_sink.LEFT, 15)
    `check(i_sink.WORDS, 5)
    `check(i_sink.copy, 16'h1234)
    `check(i_sink.gen, 1)

    `check(i_outer.W, 16)
    `check(i_outer.g_block.i_sink.W, 16)
    `check(i_outer.g_block.i_sink.copy, 16'h1234)
    `check(i_outer.g_block.i_sink.gen, 1)

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
