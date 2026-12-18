module test;
  reg a = 0, b = 0;
  reg [7:0] mem [0:3];
  event ev;

  initial begin
    #2 a = 1;
    #1 a = 0;
    #1 b = 1;
    #1 mem[1] = 8'h55;
       -> ev;
    #1 a = 1;
       b = 0;
    #1 $display("done");
  end
endmodule
