// Check that a replication of a function call is not split between the
// slices of a streaming concatenation, since that would call it again.

module test;

  function logic [3:0] f(input logic [3:0] val);
    f = val;
  endfunction

  logic [3:0] a;
  logic [7:0] r;

  initial begin
    r = {<<4{{2{f(a)}}}}; // Error: the replication is split
    $display("FAILED");
  end

endmodule
