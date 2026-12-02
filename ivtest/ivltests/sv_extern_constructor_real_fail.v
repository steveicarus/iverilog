// Check that an extern constructor definition must match the port type.

module test;
  class C;
    extern function new(input integer value);
  endclass

  function C::new(input real value); // Error: The port type differs from the prototype.
  endfunction
endmodule
