// GitHub issue #1821: Check the errors for constant expressions that use an
// interface port. Only the parameters of the interface are constants, and only
// when they are used through a port.

interface bus_if #(
  parameter int W = 8
);
  logic [W-1:0] data;
endinterface

interface other_if #(
  parameter int W = 8,
  parameter int EXTRA = 1
);
  logic [W-1:0] data;
  logic [2:0] extra;
endinterface

module sink (
  bus_if s
);
  localparam int A = s.data;
  localparam int B = s.missing;
endmodule

module wrong (
  bus_if s
);
  localparam int C = $bits(s.data);
endmodule

// The port hides the instance `s` in the module test, so the members that only
// this instance has can not be used.
module hidden (
  bus_if s
);
  localparam int F = $bits(s.extra);
  localparam int G = s.EXTRA;
endmodule

module test;

  bus_if bus();
  other_if other();

  // This instance has the same name as the ports.
  other_if s();

  sink i_sink (.s(bus));
  wrong i_wrong (.s(other));
  wrong i_open ();
  hidden i_hidden (.s(bus));

  localparam int D = bus.W;
  localparam int E = i_sink.s.W;

endmodule
