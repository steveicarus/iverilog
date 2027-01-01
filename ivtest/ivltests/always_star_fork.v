// Each branch of a fork contributes to implicit event sensitivity.
module top;
  reg a, b, y, z;

  always @* fork
    y = a;
    z = b;
  join

  initial begin
    a = 0;
    b = 0;
    #1 a = 1;
    #1 if ({y, z} !== 2'b10) begin
      $display("FAILED: change on a");
      $finish;
    end
    b = 1;
    #1 if ({y, z} !== 2'b11)
      $display("FAILED: change on b");
    else
      $display("PASSED");
  end
endmodule
