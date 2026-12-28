// GitHub issue #1857: Check the types of the alternatives when the
// conditional operator is used with class handles.

module test;

  class base;
  endclass

  class derived extends base;
  endclass

  class other;
  endclass

  base b, q;
  derived d;
  other o;
  logic s;
  int i;

  initial begin
    q = s ? b : d; // Okay
    q = s ? b : o; // Error: other is not derived from base
    d = s ? d : b; // Error: base is not derived from derived
    q = s ? b : 5; // Error: not a class
    q = 1 ? b : o; // Error: also with a constant condition
    if ((s ? b : d) == null) i = 1; // Okay
    if ((s ? b : o) == null) i = 1; // Error: no common base class
    if ((s ? b : 5) == null) i = 1; // Error: not a class
    if ((s ? 5 : null) == 5) i = 1; // Error: not a class
    i = s ? b : d; // Error: class r-value
    $display("FAILED");
  end

endmodule
