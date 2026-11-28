// Check that a class constructor cannot return a value.

module test;

  class C;
    function new;
      return this; // Error: A constructor cannot return a value.
    endfunction
  endclass

endmodule
