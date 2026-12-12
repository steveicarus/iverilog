// Check that a continuous assignment from a constant-indexed element of an
// unpacked array sees the array's declaration initializer (issue #1981).

module sub(output wire [3:0] o, input wire [3:0] i);
  assign o = i;
endmodule

module test;

logic [3:0] arr [0:1] = '{4'h1, 4'h2};
bit   [3:0] b2  [0:1] = '{4'h3, 4'h4};
real        r   [0:1] = '{1.5, 2.5};
logic [3:0] late [0:1];
bit   [3:0] none [0:1];
int         i = 1;

wire [3:0] from_arr = arr[0];
wire [3:0] from_arr1 = arr[1];
wire [3:0] from_b2 = b2[0];
wire [3:0] from_var = arr[i];
wire real  from_r = r[1];
wire [3:0] from_late = late[0];
wire [3:0] from_none = none[0];
wire [3:0] port_o;
logic [3:0] assigned;
assign assigned = arr[1];

sub u(.o(port_o), .i(arr[0]));

reg failed = 0;

task check(input [3:0] got, input [3:0] exp, input [8*16-1:0] what);
  if (got !== exp) begin
    $display("FAILED: %0s = %b, expected %b", what, got, exp);
    failed = 1;
  end
endtask

initial begin
  #1;
  check(from_arr,  4'h1,    "from_arr");
  check(from_arr1, 4'h2,    "from_arr1");
  check(from_b2,   4'h3,    "from_b2");
  check(from_var,  4'h2,    "from_var");
  check(from_late, 4'bxxxx, "from_late");
  check(from_none, 4'h0,    "from_none");
  check(port_o,    4'h1,    "port_o");
  check(assigned,  4'h2,    "assigned");
  if (from_r != 2.5) begin
    $display("FAILED: from_r = %f, expected 2.5", from_r);
    failed = 1;
  end

  // The continuous assignments still follow later changes.
  arr[0] = 4'h9;
  late[0] = 4'h5;
  #1;
  check(from_arr,  4'h9, "from_arr later");
  check(port_o,    4'h9, "port_o later");
  check(from_late, 4'h5, "from_late later");

  if (!failed)
    $display("PASSED");
end

endmodule
