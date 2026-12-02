// Check that an extern constructor definition must match the port width.

module test;
  class C;
    extern function new(input logic [7:0] value);
  endclass

  function C::new(input logic [3:0] value); // Error: The port width differs from the prototype.
  endfunction
endmodule
