// A parameterized class scope in an out-of-block method name is a syntax error.

module test;
  class P #(int W = 8);
    extern function f();
  endclass

  function P#(8)::f();
    return 1'b0;
  endfunction
endmodule
