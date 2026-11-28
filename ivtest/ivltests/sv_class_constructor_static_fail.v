// Check that a constructor cannot be a static method.

module test;
  class C;
    static function new(); // Error: A constructor cannot be static.
    endfunction
  endclass
endmodule
