// Check that an extern constructor definition must match unpacked dimensions.

module test;
  class C;
    extern function new(input integer value[2]);
  endclass

  function C::new(input integer value[3]); // Error: The unpacked dimensions differ from the prototype.
  endfunction
endmodule
