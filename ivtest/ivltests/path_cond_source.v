// The source of a module path can also be part of the condition of the path,
// or can change together with another input of the condition. Check that this
// selects the same delays for all kinds of conditions.
`timescale 1ns/1ns

// The condition is the source itself.
module src_only(output Y, input A);
  assign Y = A;
  specify
    if (A) (A => Y) = (2, 2);
    ifnone (A => Y) = (7, 7);
  endspecify
endmodule

module two_conditions(output Y, input A);
  assign Y = A;
  specify
    if (A) (A => Y) = (2, 2);
    if (!A) (A => Y) = (7, 7);
  endspecify
endmodule

module vector(output [1:0] Y, input A);
  assign Y = {2{A}};
  specify
    if (A) (A *> Y) = (2, 2);
    ifnone (A *> Y) = (7, 7);
  endspecify
endmodule

// The condition needs gates, so it follows the output of the cell.
module compound(output Y, input A, input E);
  buf (Y, A);
  specify
    if ((A == 1'b1) && (E == 1'b1)) (A => Y) = (2, 2);
    ifnone (A => Y) = (7, 7);
  endspecify
endmodule

// A usual cell. Only the other input selects the delay.
module exor(output Y, input A, input B);
  xor (Y, A, B);
  specify
    if (B == 1'b0) (A => Y) = (2, 3);
    if (B == 1'b1) (A => Y) = (4, 5);
    if (A == 1'b0) (B => Y) = (6, 7);
    if (A == 1'b1) (B => Y) = (8, 9);
  endspecify
endmodule

module test;
  reg A = 0, E = 1, B = 0;
  wire Y1, Y2, Y4, Y5;
  wire [1:0] Y3;
  reg failed = 0;

  src_only       u1(Y1, A);
  two_conditions u2(Y2, A);
  vector         u3(Y3, A);
  compound       u4(Y4, A, E);
  exor           u5(Y5, A, B);

  time t1, t2, t3, t4, t5, start;
  always @(Y1) t1 = $time - start;
  always @(Y2) t2 = $time - start;
  always @(Y3) t3 = $time - start;
  always @(Y4) t4 = $time - start;
  always @(Y5) t5 = $time - start;

  task check(input integer num, input time got, input time want);
    if (got !== want) begin
      $display("FAILED: at %0t output Y%0d took %0t instead of %0t",
               start, num, got, want);
      failed = 1;
    end
  endtask

  initial begin
    #20 start = $time; A = 1;
    #15 check(1, t1, 2); check(2, t2, 2); check(3, t3, 2);
        check(4, t4, 7); check(5, t5, 2);
    #5  start = $time; A = 0;
    #15 check(1, t1, 7); check(2, t2, 7); check(3, t3, 7);
        check(4, t4, 2); check(5, t5, 3);

    // The other input selects the delay without a change of its own.
    #5  B = 1;
    #20 start = $time; A = 1;
    #15 check(5, t5, 5);
    #5  start = $time; A = 0;
    #15 check(5, t5, 4);

    // Another input of the condition changes at the same time.
    #5  E = 0;
    #20 start = $time; A = 1; E = 1;
    #15 check(4, t4, 7);
    #5  start = $time; A = 0; E = 0;
    #15 check(4, t4, 2);

    if (!failed) $display("PASSED");
    $finish(0);
  end
endmodule
