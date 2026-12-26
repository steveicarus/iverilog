// Three different signals have the same dot-joined full name.
// Request each q explicitly, repeat one, then include both scopes.
// Each scope should contribute its other signal exactly once.
module leaf;
  reg q, other;
endmodule

module branch;
  leaf b();
endmodule

module test;
  branch a();
  leaf \a.b ();
  reg \a.b.q ;

  integer fd, nvars, tick, failed;
  reg [8*128:1] line;
  reg [8*16:1] kind;
  reg [4:0] rises;

  initial begin
    $dumpfile("work/vcd_dotted_names.vcd");
    $dumpvars(0, a.b.q, \a.b .q, \a.b.q , a.b.q);
    $dumpvars(0, a.b, \a.b );
    $dumpvars(0, a.b, \a.b .other);

    a.b.q = 0;
    \a.b .q = 0;
    \a.b.q = 0;
    a.b.other = 0;
    \a.b .other = 0;
    #1 a.b.q = 1;
    #1 \a.b .q = 1;
    #1 \a.b.q = 1;
    #1 a.b.other = 1;
    #1 \a.b .other = 1;
    #1 $dumpflush;

    fd = $fopen("work/vcd_dotted_names.vcd", "r");
    nvars = 0;
    rises = 0;
    tick = 0;
    failed = 0;
    while (fd && $fgets(line, fd)) begin
      if ($sscanf(line, "$var %s", kind) == 1) nvars = nvars + 1;
      if ($sscanf(line, "#%d", tick) != 1 && tick >= 1 && tick <= 5)
        if ($sscanf(line, "1%s", kind) == 1) rises[tick-1] = 1;
    end
    if (fd) $fclose(fd);
    if (nvars != 5) begin
      $display("Expected five VCD declarations, got %0d", nvars);
      failed = 1;
    end
    if (rises != 5'b11111) begin
      $display("Expected rises at ticks 1 to 5, got %b", rises);
      failed = 1;
    end
    if (!failed) $display("PASSED");
  end
endmodule
