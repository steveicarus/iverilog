// Check that an event can be declared in a class, and that the methods
// of the class can wait for it and trigger it.

module test;

  class c;
    event e;
    int woke_at = -1;

    task w();
      @(e);
      woke_at = $time;
    endtask

    function void t();
      -> e;
    endfunction
  endclass

  c o;

  initial begin
    o = new;
    fork
      o.w();
    join_none
    #5 o.t();
    #3;
    if (o.woke_at == 5)
      $display("PASSED");
    else
      $display("FAILED: woke at %0d, expected 5", o.woke_at);
  end

endmodule
