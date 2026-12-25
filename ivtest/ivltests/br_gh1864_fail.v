// Check that a static method can not call an inherited method that is not
// static, because there is no object to call it on.

module test;

  class B;
    function int value(); return 1; endfunction
  endclass

  class C extends B;
    static function int get(); return value(); endfunction
  endclass

  initial $display("FAILED: %0d", C::get());

endmodule
