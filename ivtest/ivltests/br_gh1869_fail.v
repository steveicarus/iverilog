// GitHub issue #1869: Check the errors for names that a class does not inherit.

class Base;
  typedef int item_t;
  localparam int COUNT = 4;
  local static int secret = 1;
endclass

class Derived extends Base;
  missing_t a;

  static function int get;
    return secret;
  endfunction

  static function void set(int value);
    secret = value;
  endfunction
endclass

// This class does not extend the base class.
class Other;
  item_t b;

  function int count;
    return COUNT;
  endfunction
endclass

module test;

  Derived d;
  Other o;
  item_t c;

endmodule
