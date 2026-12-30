// GitHub issue #1466: Check the errors for ports with unpacked dimensions, and
// for a net with too many indices. Some of these used to be a failed assertion.

module size(o);
  output [7:0] o[0:3];
  reg [7:0] o[0:4];
endmodule

module range(o);
  output [7:0] o[3:0];
  reg [7:0] o[0:3];
endmodule

module not_array(o);
  output [7:0] o[0:3];
  reg [7:0] o;
endmodule

module too_many(o);
  output [1:0] o[0:1];
  assign o[0][0][0] = 1'b0;
endmodule

module inout_port(io);
  inout io[0:1];
endmodule

module inout_net(io);
  inout wire io[0:1];
endmodule

module test;

  wire [1:0] a;
  wire b[0:1];

  assign a[0][0] = 1'b0;

  size i_size ();
  range i_range ();
  not_array i_not_array ();
  too_many i_too_many ();
  inout_port i_inout_port (b);
  inout_net i_inout_net (b);

  task check_task;
    input [7:0] x[0:2];
    reg [7:0] x[0:1];
    $display("%d", x[0]);
  endtask

endmodule
