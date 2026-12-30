// Check a task and a void function with an array argument. They can not be
// translated to Verilog-95, which must give an error message.

module test;
  reg [7:0] a[1:0];
  reg [7:0] y;

  task fill(output reg [7:0] x[1:0], input [7:0] n);
    x[0] = n;
    x[1] = n + 8'd1;
  endtask

  function void last(input reg [7:0] x[1:0]);
    y = x[1];
  endfunction

  initial begin
    fill(a, 8'd5);
    last(a);
    if (a[0] === 8'd5 && a[1] === 8'd6 && y === 8'd6)
      $display("PASSED");
    else
      $display("FAILED: %0d %0d %0d", a[0], a[1], y);
  end
endmodule
