// Check that an extern constructor cannot be a virtual method.

module test;
  class C;
    extern virtual function new(); // Error: A constructor cannot be virtual.
  endclass

  function C::new();
  endfunction
endmodule
