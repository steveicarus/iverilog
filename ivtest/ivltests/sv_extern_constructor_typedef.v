// Check that an extern constructor port can match a typedef in the prototype.

module test;
  class C;
    typedef logic [7:0] value_t;
    value_t value;

    extern function new(input value_t arg);
  endclass

  function C::new(input logic [7:0] arg);
    value = arg;
  endfunction

  C obj;

  initial begin
    obj = new(8'ha5);

    if (obj.value !== 8'ha5) begin
      $display("FAILED");
    end else begin
      $display("PASSED");
    end
  end
endmodule
