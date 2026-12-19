// Check that events scheduled after, at, and before the last pending time
// all run at the right time, including when the event list empties and is
// filled again, and when many distinct future times are pending.
module top;
  reg [31:0] y, z, q;
  integer i, errors, seen;

  // Delayed nonblocking assignments from one process: after the last
  // pending time, at it, before it, and after it again.
  initial begin
    errors = 0;
    y <= #100 1;
    y <= #300 3;
    y <= #300 4;   // Same time as the last one: this one must win.
    y <= #200 2;   // Before the last pending time.
    y <= #400 5;   // After it again.
    #150 if (y !== 1) begin $display("FAILED: y at 150 is %0d", y); errors = errors + 1; end
    #100 if (y !== 2) begin $display("FAILED: y at 250 is %0d", y); errors = errors + 1; end
    #100 if (y !== 4) begin $display("FAILED: y at 350 is %0d", y); errors = errors + 1; end
    #100 if (y !== 5) begin $display("FAILED: y at 450 is %0d", y); errors = errors + 1; end
  end

  // From a later time, schedule at the time of the last pending event
  // and just after it.
  initial begin
    #10 z <= #290 7;   // Lands at 300, where y's events already are.
    z <= #292 8;
    #289 if (z !== 32'bx) begin $display("FAILED: z at 299 is %0d", z); errors = errors + 1; end
    #2 if (z !== 7) begin $display("FAILED: z at 301 is %0d", z); errors = errors + 1; end
    #2 if (z !== 8) begin $display("FAILED: z at 303 is %0d", z); errors = errors + 1; end
  end

  // After everything above has run, nothing else is pending; schedule
  // again into the empty list and then after that event.
  initial begin
    #1000 z <= #5 9;
    z <= #10 10;
    #6 if (z !== 9) begin $display("FAILED: z at 1006 is %0d", z); errors = errors + 1; end
    #5 if (z !== 10) begin $display("FAILED: z at 1011 is %0d", z); errors = errors + 1; end
  end

  // Many distinct pending times: each step schedules an assignment
  // further out than all the others.
  initial begin
    seen = 0;
    #2000;
    for (i = 0; i < 5000; i = i + 1)
      #1 q <= #100000 i;
  end
  always @(q) begin
    if (q !== $time - 102001) begin
      $display("FAILED: q is %0d at %0t", q, $time);
      errors = errors + 1;
    end
    seen = seen + 1;
  end

  initial begin
    #200000;
    if (seen !== 5000) begin
      $display("FAILED: q changed %0d times, expected 5000", seen);
      errors = errors + 1;
    end
    if (errors == 0) $display("PASSED");
    $finish;
  end
endmodule
