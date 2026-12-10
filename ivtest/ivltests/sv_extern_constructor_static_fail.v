// Check that an extern constructor cannot be a static method.

module test;
  class C;
    extern static function new(); // Error: A constructor cannot be static.
  endclass

  function C::new();
  endfunction
endmodule
