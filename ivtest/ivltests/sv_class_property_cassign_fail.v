// Procedural continuous assignments cannot target non-static properties.

module test;
  class C;
    int x;
    string s;
    real r;
    int q[$];

    task drive;
      force x = 7;
      release x;
    endtask
  endclass

  C c;
  int y;

  initial begin
    c = new;
    assign c.x = 7;
    deassign c.x;
    force c.x = 7;
    release c.x;
    assign c.s = "abc";
    force c.s = "abc";
    assign c.r = 1.5;
    force c.q[0] = 7;
    assign {y, c.x} = 64'h1234;
    force {c.x, y} = 64'h5678;
  end
endmodule
