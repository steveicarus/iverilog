// Regression test for GitHub issue #1866
// The enumeration methods must work on a class property.

typedef enum { RED, GREEN, BLUE } color_e;
typedef enum logic signed [3:0] { NEG = -2, POS = 1, UNK = 4'b10x1 } state_e;
typedef enum logic [69:0] { WIDE_A = 70'h3f_0000_0001_0000_0003,
                            WIDE_B = 70'h3f_0000_0000_0000_0003 } wide_e;

class Base;
  color_e c = GREEN;
  static color_e sc = BLUE;

  function string name_of_c();
    return c.name();
  endfunction

  function string name_of_this_c();
    return this.c.name();
  endfunction

  function string name_of_sc();
    return sc.name();
  endfunction

  function void step();
    c = c.next();
  endfunction
endclass

class Derived extends Base;
  state_e s = NEG;
  wide_e w = WIDE_A;

  function string inherited_name();
    return c.name();
  endfunction

  function string super_name();
    return super.c.name();
  endfunction
endclass

module test;
  Derived obj;
  bit failed = 1'b0;
  string all;

  task check_str(string what, string got, string want);
    if (got != want) begin
      $display("FAILED: %s: got '%s', expected '%s'", what, got, want);
      failed = 1'b1;
    end
  endtask

  task check_int(string what, int got, int want);
    if (got !== want) begin
      $display("FAILED: %s: got %0d, expected %0d", what, got, want);
      failed = 1'b1;
    end
  endtask

  initial begin
    obj = new;

    // name() in a method, and through an object handle.
    check_str("c.name()", obj.name_of_c(), "GREEN");
    check_str("this.c.name()", obj.name_of_this_c(), "GREEN");
    check_str("inherited c.name()", obj.inherited_name(), "GREEN");
    check_str("super.c.name()", obj.super_name(), "GREEN");
    check_str("obj.c.name()", obj.c.name(), "GREEN");

    // A static property.
    check_str("sc.name()", obj.name_of_sc(), "BLUE");
    check_str("obj.sc.name()", obj.sc.name(), "BLUE");

    // The other methods.
    check_int("num()", obj.c.num(), 3);
    check_int("first()", obj.c.first(), RED);
    check_int("last()", obj.c.last(), BLUE);
    check_int("next()", obj.c.next(), BLUE);
    check_int("prev()", obj.c.prev(), RED);
    check_int("next(2)", obj.c.next(2), RED);
    check_int("prev(3)", obj.c.prev(3), GREEN);

    // The value is read when the method is called.
    obj.step();
    check_str("name() after step()", obj.c.name(), "BLUE");
    all = "";
    repeat (3) begin
      obj.c = obj.c.next();
      all = {all, obj.c.name(), " "};
    end
    check_str("loop", all, "RED GREEN BLUE ");

    // A value that has no name.
    obj.c = color_e'(7);
    check_str("name() of 7", obj.c.name(), "");

    // A signed 4-state enumeration.
    check_str("s.name()", obj.s.name(), "NEG");
    if (!(obj.s.first() < 0)) begin
      $display("FAILED: s.first() is not signed");
      failed = 1'b1;
    end
    obj.s = obj.s.prev();
    check_str("s.name() with x", obj.s.name(), "UNK");
    if (obj.s.next() !== NEG) begin
      $display("FAILED: s.next(): got %b", obj.s.next());
      failed = 1'b1;
    end

    // An enumeration of more than 64 bits.
    check_str("w.name()", obj.w.name(), "WIDE_A");
    obj.w = obj.w.next();
    check_str("w.name() after next()", obj.w.name(), "WIDE_B");

    if (!failed) $display("PASSED");
  end
endmodule
