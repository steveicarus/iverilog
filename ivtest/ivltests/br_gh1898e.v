// Check that a process that waits for the event of an object can be
// disabled, that the object can be dropped while processes wait for its
// event or after they were disabled, and that the simulation can end
// while a process still waits.

module test;

  class C;
    event e;

    task w();
      @e;
      $display("FAILED: the disabled task woke up");
    endtask
  endclass

  C o, p, q;
  bit woke;
  int na, nb;

  initial begin
    // Disabled processes are not woken up by a later trigger.
    o = new;
    fork
      begin @(o.e); woke = 1; end
      begin @(o.e); woke = 1; end
      o.w();
    join_none
    #1 disable fork;
    -> o.e;
    #1;

    // The object goes away after the processes were disabled.
    repeat (3) begin
      o = new;
      fork
        begin @(o.e); woke = 1; end
        o.w();
      join_none
      #1 disable fork;
      o = null;
      #1;
    end

    // A named block that waits is disabled.
    p = new;
    fork
      begin : blk
        @(p.e);
        woke = 1;
      end
      #1 disable blk;
    join
    -> p.e;
    p = null;
    #1;

    // The handle goes away while a process waits. The process holds the
    // event, but nothing can trigger it any more.
    q = new;
    fork
      begin @(q.e); woke = 1; end
    join_none
    #1 q = null;
    #1;

    // A copy of an object has an event that can be waited for and
    // triggered as well.
    o = new;
    p = new o;
    fork
      begin @(o.e) na += 1; end
      begin @(p.e) nb += 1; end
    join_none
    #1 -> o.e;
    #1 -> p.e;
    #1;
    if (na !== 1 || nb !== 1) begin
      $display("FAILED: na=%0d nb=%0d", na, nb);
      woke = 1;
    end

    // A process still waits when the simulation ends.
    o = new;
    fork
      begin @(o.e); $display("FAILED: woke up at the end"); end
    join_none
    #1;

    if (woke)
      $display("FAILED");
    else
      $display("PASSED");
  end

endmodule
