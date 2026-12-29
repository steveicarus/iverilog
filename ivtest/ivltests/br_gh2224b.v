// Copyright (c) 2026 Srinivasan Venkataramanan (AsFigo, https://www.asfigo.com)
// br_gh2224b.v - Regression for GitHub issue #2224
// Output and inout arguments of an automatic task, bound to a class property
// or to an element of an array or an associative array, in a task called from
// another automatic scope. Any index in the actual argument is a variable of
// the calling scope.
//
// Before the fix, an inout handle bound to a property aborted vvp, and an
// element of an array of handles or of an associative array aborted it with
// a segmentation fault.

class Item;
  int val;
endclass

class Port;
  task get(output Item t, input int v);
    t = new;
    t.val = v;
  endtask

  task get_io(inout Item t, input int v);
    t.val = t.val + v;
  endtask

  task get_int(output int t, input int v);
    t = v;
  endtask
endclass

class User;
  Item fx[2];
  Item single;
  int  ival;
  Port p;

  function new;
    p = new;
  endfunction

  function Item get_single();
    return single;
  endfunction

  function Item get_fx(input int i);
    return fx[i];
  endfunction

  task t_inout_property();
    single = new;
    single.val = 10;
    p.get_io(single, 5);
  endtask

  task t_int_property();
    p.get_int(ival, 9);
  endtask

  task t_fixed_array_property();
    int i;
    i = 1;
    p.get(fx[i], 8);
  endtask
endclass

module main;
  User u;
  Item a;
  Item arr_loc[3];
  Item map[int];
  int  errors = 0;

  task automatic t_array_element();
    int i;
    Port pt;
    pt = new;
    i = 1;
    pt.get(arr_loc[i], 6);
  endtask

  task automatic t_assoc_element();
    int k;
    Port pt;
    pt = new;
    k = 4;
    pt.get(map[k], 12);
  endtask

  initial begin
    u = new;

    u.t_inout_property();
    a = u.get_single();
    if (a.val !== 15) begin
      $display("FAILED: inout property val=%0d", a.val);
      errors += 1;
    end

    u.t_int_property();
    if (u.ival !== 9) begin
      $display("FAILED: int property");
      errors += 1;
    end

    u.t_fixed_array_property();
    a = u.get_fx(1);
    if (a == null) begin
      $display("FAILED: fixed array property element is null");
      errors += 1;
    end else if (a.val !== 8) begin
      $display("FAILED: fixed array property element val=%0d", a.val);
      errors += 1;
    end

    t_array_element();
    a = arr_loc[1];
    if (a == null) begin
      $display("FAILED: module array element is null");
      errors += 1;
    end else if (a.val !== 6) begin
      $display("FAILED: module array element val=%0d", a.val);
      errors += 1;
    end

    t_assoc_element();
    a = map[4];
    if (a == null) begin
      $display("FAILED: associative array element is null");
      errors += 1;
    end else if (a.val !== 12) begin
      $display("FAILED: associative array element val=%0d", a.val);
      errors += 1;
    end

    if (errors == 0) $display("PASSED");
  end
endmodule
