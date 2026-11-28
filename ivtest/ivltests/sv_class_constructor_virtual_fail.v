// Check that a constructor cannot be a virtual method.

module test;
  class C;
    virtual function new(); // Error: A constructor cannot be virtual.
    endfunction
  endclass
endmodule
