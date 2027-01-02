// Check that continue is an error when it would leave a fork, for each kind of
// loop, join and number of branches.

module test;

  int i;
  int a[2];
  int d[];
  int q[string];

  initial begin
    for (i = 0; i < 2; i = i + 1)
      fork
        continue;
        #1;
      join
    forever
      fork
        #1 continue;
      join
    repeat (2)
      fork
        #1;
        begin
          i = 1;
          if (i == 1) continue;
        end
      join_any
    while (i < 2)
      fork : named
        continue;
      join_any
    do
      fork
        continue;
      join_none
    while (i < 2);
    foreach (a[k])
      fork
        continue;
        #1;
      join
    foreach (d[k])
      fork
        continue;
      join
    foreach (q[k])
      fork
        continue;
        #1;
      join
    while (i < 2)
      fork
        continue;
      join_any
    repeat (2)
      fork
        #1;
        continue;
      join_none
    // The loop is inside of the outer fork, but not of the inner one.
    fork
      forever begin
        fork
          repeat (2) #1;
          continue;
        join
        continue;
      end
    join
    $display("FAILED");
  end

endmodule
