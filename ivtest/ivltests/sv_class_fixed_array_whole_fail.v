// Check that incompatible values cannot be assigned to a whole fixed size
// array property or passed to an unpacked array task output argument.

module test;

  class H;
    int x;
  endclass

  class C;
    int a[3];
    string s[2];
    H h[2];
  endclass

  task automatic fill(output logic [7:0] o[3]);
    o[0] = 1; o[1] = 2; o[2] = 3;
  endtask

  C c;

  initial begin
    c = new;
    c.a = null;
    c.a = 5;
    c.s = "x";
    c.h = null;
    fill(c.a);
  end

endmodule
