// Check that a class property does not hide the return type of a method that is
// defined outside of the class. The return type is not in the scope of the class
// (IEEE 1800-2017 8.24).

typedef byte T;

class C;
  extern static function T f();
  extern static function byte g();
  int T;
endclass

function T C::f();
  return 257;
endfunction

function T C::g();
  return 258;
endfunction

module test;
  initial begin
    if (C::f() === 1 && C::g() === 2) begin
      $display("PASSED");
    end else begin
      $display("FAILED");
    end
  end
endmodule
