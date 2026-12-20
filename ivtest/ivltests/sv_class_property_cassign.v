// Ordinary variables and static properties allow procedural continuous
// assignments. Non-static properties still allow blocking assignments.

module test;
  class C;
    static int x;
    int value;
  endclass

  C c;
  int v;

  initial begin
    c = new;
    c.value = 3;
    if (c.value !== 3) $fatal(1, "Blocking assignment failed");

    assign v = 4;
    assign c.x = 5;
    if (v !== 4 || C::x !== 5) $fatal(1, "assign failed");
    deassign v;
    deassign c.x;
    v = 0;
    C::x = 0;
    if (v !== 0 || C::x !== 0) $fatal(1, "deassign failed");

    force v = 6;
    force C::x = 7;
    if (v !== 6 || C::x !== 7) $fatal(1, "force failed");
    release v;
    release C::x;
    v = 8;
    C::x = 9;
    if (v !== 8 || C::x !== 9) $fatal(1, "release failed");

    force C::x = v;
    if (C::x !== 8) $fatal(1, "force from variable failed");
    v = 10;
    #1;
    if (C::x !== 10) $fatal(1, "force did not follow variable");
    release C::x;
    $display("PASSED");
  end
endmodule
