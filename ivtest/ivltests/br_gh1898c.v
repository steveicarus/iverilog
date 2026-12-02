// Check events in a base class, a derived class and a parameterized
// class, a local event, and a process that waits for an event in a loop.

module test;

  class Base;
    event started, done;
    local event priv;
    int cnt;

    task run();
      forever begin
        @(done);
        cnt += 1;
      end
    endtask

    task wait_priv();
      @priv cnt += 1000;
    endtask

    function void kick();
      -> priv;
    endfunction
  endclass

  class Derived extends Base;
    event extra;
    int seen;

    task watch();
      @(started) seen += 1;
      @(extra) seen += 10;
      @(super.done) seen += 100;
    endtask

    function void finish();
      -> super.done;
    endfunction
  endclass

  class Box #(type T = int);
    event changed;
    T val;

    task put(T v);
      val = v;
      -> changed;
    endtask

    task get(output T v);
      @changed;
      v = val;
    endtask
  endclass

  Derived d;
  Base bh;
  Box #(logic [7:0]) bx;
  Box by;
  logic [7:0] got8;
  int got32;
  int w1, w2, w3;
  bit failed;

  initial begin
    d = new;
    bh = d;
    bx = new;
    by = new;
    fork
      d.run();
      d.watch();
      d.wait_priv();
      begin @(d.done) w1 = 1; end
      begin @(bh.done) w2 = 1; end
      begin @(d.started) w3 = 1; end
      bx.get(got8);
      by.get(got32);
    join_none

    #1 -> d.started;
    #1;
    if (d.seen !== 1 || w3 !== 1 || w1 !== 0 || w2 !== 0 || d.cnt !== 0) begin
      $display("FAILED 1: seen=%0d w3=%0d w1=%0d w2=%0d cnt=%0d",
               d.seen, w3, w1, w2, d.cnt);
      failed = 1;
    end

    // watch() waits for extra now, so this does not move it on.
    -> bh.done;
    #1;
    if (d.seen !== 1 || w1 !== 1 || w2 !== 1 || d.cnt !== 1) begin
      $display("FAILED 2: seen=%0d w1=%0d w2=%0d cnt=%0d",
               d.seen, w1, w2, d.cnt);
      failed = 1;
    end

    -> d.extra;
    #1;
    if (d.seen !== 11) begin
      $display("FAILED 3: seen=%0d", d.seen);
      failed = 1;
    end

    d.finish();
    #1;
    if (d.seen !== 111 || d.cnt !== 2) begin
      $display("FAILED 4: seen=%0d cnt=%0d", d.seen, d.cnt);
      failed = 1;
    end

    repeat (3) begin
      -> d.done;
      #1;
    end
    if (d.cnt !== 5) begin
      $display("FAILED 5: cnt=%0d", d.cnt);
      failed = 1;
    end

    d.kick();
    #1;
    if (d.cnt !== 1005) begin
      $display("FAILED 6: cnt=%0d", d.cnt);
      failed = 1;
    end

    // Each specialization of the class has its own objects.
    bx.put(8'ha5);
    #1;
    if (got8 !== 8'ha5 || got32 !== 0) begin
      $display("FAILED 7: got8=%h got32=%0d", got8, got32);
      failed = 1;
    end

    by.put(77);
    #1;
    if (got32 !== 77) begin
      $display("FAILED 8: got32=%0d", got32);
      failed = 1;
    end

    if (!failed)
      $display("PASSED");
    $finish(0);
  end

endmodule
