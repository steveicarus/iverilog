// Check that a non-blocking assignment to a class property, or to a select
// of a class property, is an error. It is not supported.

class C;
  logic [7:0] v;
endclass

module test;
  C obj = new;
  logic x;

  initial begin
    obj.v <= 8'h00;
    obj.v[3] <= 1'b1;
    {x, obj.v[7:4]} <= 5'h00;
    $display("FAILED");
  end
endmodule
