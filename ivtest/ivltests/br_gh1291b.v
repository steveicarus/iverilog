// Check that an instance with one signal on several ports does not change
// the sensitivity of the other instances of the same module. The first
// instance used to replace the events of the others, so that they missed
// changes of the ports that are not connected to that signal (issue #1291).

module comb(output reg o, input wire x, input wire y, input wire z);
  always @* o = x & y & z;
endmodule

module waiter(output reg o, input wire x, input wire y);
  initial begin
    o = 1'b0;
    wait (x & y);
    o = 1'b1;
  end
endmodule

module test;

  reg a, b;
  wire [4:0] c;
  wire [2:0] w;

  comb c0 (c[0], a, a, a);
  comb c1 (c[1], b, a, a);
  comb c2 (c[2], a, b, a);
  comb c3 (c[3], a, a, b);
  comb c4 (c[4], b, b, a);

  waiter w0 (w[0], a, a);
  waiter w1 (w[1], b, a);
  waiter w2 (w[2], a, b);

  reg failed = 1'b0;

  initial begin
    a = 1'b1;
    b = 1'b0;
    #1;
    if (c !== 5'b00001 || w !== 3'b001) begin
      $display("FAILED: c = %b, w = %b, expected 00001 001", c, w);
      failed = 1'b1;
    end

    b = 1'b1;
    #1;
    if (c !== 5'b11111 || w !== 3'b111) begin
      $display("FAILED: c = %b, w = %b, expected 11111 111", c, w);
      failed = 1'b1;
    end

    b = 1'b0;
    #1;
    if (c !== 5'b00001) begin
      $display("FAILED: c = %b, expected 00001", c);
      failed = 1'b1;
    end

    if (!failed)
      $display("PASSED");
  end

endmodule
