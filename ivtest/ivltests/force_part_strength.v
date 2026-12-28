// A forced bit must not strengthen its neighbor. Releasing the bit
// must also leave a second force in effect.
module test;
  wire [1:0] q, out;
  assign (weak1, weak0) q = 2'b00;
  nmos pass[1:0] (out, q, 1'b1);
  pullup (out[0]), (out[1]);

  integer errors;
  task check;
    input [1:0] expected;
    begin
      if (out !== expected) begin
        $display("At %0t expected %b, got %b", $time, expected, out);
        errors = errors + 1;
      end
    end
  endtask

  initial begin
    errors = 0;
    #1 check(2'b11);
    force q[0] = 1'b0;
    #1 check(2'b10);
    force q[1] = 1'b0;
    #1 check(2'b00);
    release q[0];
    #1 check(2'b01);
    release q[1];
    #1 check(2'b11);
    if (errors == 0) $display("PASSED");
  end
endmodule
