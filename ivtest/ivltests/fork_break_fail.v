// Check that break is an error when it would leave a fork, for each kind of
// loop, join and number of branches.

module test;

  int i;
  int a[2];
  int d[];
  int q[string];

  initial begin
    for (i = 0; i < 2; i = i + 1)
      fork
        break;
        #1;
      join
    forever
      fork
        #1 break;
      join
    repeat (2)
      fork
        #1;
        begin
          i = 1;
          if (i == 1) break;
        end
      join_any
    while (i < 2)
      fork : named
        break;
      join_any
    do
      fork
        break;
      join_none
    while (i < 2);
    foreach (a[k])
      fork
        break;
        #1;
      join
    foreach (d[k])
      fork
        break;
      join
    foreach (q[k])
      fork
        break;
        #1;
      join
    while (i < 2)
      fork
        break;
      join_any
    repeat (2)
      fork
        #1;
        break;
      join_none
    // The loop is inside of the outer fork, but not of the inner one.
    fork
      forever begin
        fork
          repeat (2) #1;
          break;
        join
        break;
      end
    join
    $display("FAILED");
  end

endmodule
