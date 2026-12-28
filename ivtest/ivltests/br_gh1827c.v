// GitHub issue #1827: Check that a static class property that is named with
// the scope of the class is written by an output port, a continuous assignment
// and the start of a for loop, and not a variable of the module that has the
// same name.

class C;
  static logic [7:0] a;
  static logic [7:0] b;
  static int i;
endclass

module source (
  output logic [7:0] value
);
  assign value = 8'haa;
endmodule

module test;

  logic [7:0] a;
  logic [7:0] b;
  int i = -1;
  int count = 0;

  source i_a (.value(C::a));
  assign C::b = 8'h55;

  initial begin
    #1;
    for (C::i = 0; C::i < 4; C::i++) begin
      count++;
    end

    if (C::a === 8'haa && C::b === 8'h55 && C::i === 4 && count === 4 &&
        a === 8'hxx && b === 8'hxx && i === -1) begin
      $display("PASSED");
    end else begin
      $display("FAILED: C::a=%h C::b=%h C::i=%0d count=%0d a=%h b=%h i=%0d",
               C::a, C::b, C::i, count, a, b, i);
    end
  end

endmodule
