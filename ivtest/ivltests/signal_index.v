module leaf(output [2:0] q);
  reg a, m, z;
  assign q = {a, m, z};
endmodule

module test;
  wire [2:0] l, r;
  leaf left(l), right(r);
  initial begin
    {left.a, left.m, left.z} = 3'b101;
    {right.a, right.m, right.z} = 3'b010;
    left.a <= right.a;
    right.z <= left.z;
    #1;
    if ({l, r} !== 6'b001011)
      $display("FAILED");
    else
      $display("PASSED");
  end
endmodule
