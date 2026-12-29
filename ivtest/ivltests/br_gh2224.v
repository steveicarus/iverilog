// Copyright (c) 2026 Srinivasan Venkataramanan (AsFigo, https://www.asfigo.com)
// br_gh2224.v - Regression for GitHub issue #2224
// A class handle returned in an output argument of an automatic task must be
// copied to a class property of the caller, whether the property is declared
// in the calling class, inherited from a base class, or reached through
// another handle.
//
// Before the fix, vvp aborted with an assertion in class_type::set_object,
// because the property was looked up in the object of the called task.

class Item;
  int val;
endclass

class Port;
  int calls;

  task get(output Item t, input int v);
    t = new;
    t.val = v;
    calls += 1;
  endtask
endclass

class Base;
  Item base_req;
endclass

class User extends Base;
  Item req;
  Port p;

  function new;
    p = new;
  endfunction

  task run_own(input int v);
    p.get(req, v);
  endtask

  task run_inherited(input int v);
    p.get(base_req, v);
  endtask

  task run_through_handle(User other, input int v);
    p.get(other.req, v);
  endtask
endclass

module main;
  User u, w;
  Item loc;
  Port port;
  int errors = 0;

  task check(input string what, input Item it, input int want);
    if (it == null) begin
      $display("FAILED: %s is null", what);
      errors += 1;
    end else if (it.val !== want) begin
      $display("FAILED: %s val=%0d, expected %0d", what, it.val, want);
      errors += 1;
    end
  endtask

  initial begin
    u = new;
    w = new;

    // a property of the calling class
    u.run_own(11);
    check("own property", u.req, 11);

    // a property inherited from a base class
    u.run_inherited(22);
    check("inherited property", u.base_req, 22);

    // a property of another object
    u.run_through_handle(w, 33);
    check("property through a handle", w.req, 33);

    // the first result is still there after the later calls
    loc = u.req;
    check("own property after later calls", loc, 11);

    // the called task's own object was used for its own property
    port = u.p;
    if (port.calls !== 3) begin
      $display("FAILED: calls=%0d, expected 3", port.calls);
      errors += 1;
    end

    // a local variable of the caller, as a control
    port.get(loc, 44);
    check("local variable", loc, 44);

    if (errors == 0) $display("PASSED");
  end
endmodule
