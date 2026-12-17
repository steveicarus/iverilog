// A write to the middle of t must leave both outer bits in the
// implicit sensitivity list of the block that reads the whole vector.
module test;
  logic [1:0] a, b;
  logic [3:0] t, y;

  assign t[0] = a[0];
  assign t[3] = a[1];

  always_comb begin
    t[2:1] = b;
    y = t;
  end

  initial begin
    a = 0;
    b = 0;
    #1 b = 3;
    #1 a = 1;
    #1 if (y !== 4'b0111) begin
      $display("FAILED: low bit change, y=%b", y);
      $finish;
    end
    a = 3;
    #1 if (y !== 4'b1111) begin
      $display("FAILED: high bit change, y=%b", y);
      $finish;
    end
    $display("PASSED");
  end
endmodule
