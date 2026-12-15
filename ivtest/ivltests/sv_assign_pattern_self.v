// Read the old elements before a blocking assignment replaces them.
module test;
  class item;
  endclass

  int a[0:1], d[], q[$], bounded[$:1];
  int calls, observed;
  item x, y, handles[$];
  bit failed;

  function automatic int observe;
    calls++;
    observed = bounded[0];
    return 33;
  endfunction

  initial begin
    a = '{11,22};
    d = '{11,22};
    q = '{11,22};
    bounded = '{11,22};
    a = '{a[1],a[0]};
    d = '{d[1],d[0]};
    q = '{q[1],q[0]};
    bounded = '{bounded[1],bounded[0],observe()};
    if (a[0] !== 22 || a[1] !== 11) failed = 1;
    if (d.size() != 2 || d[0] !== 22 || d[1] !== 11) failed = 1;
    if (q.size() != 2 || q[0] !== 22 || q[1] !== 11) failed = 1;
    if (bounded.size() != 2 || bounded[0] !== 22 || bounded[1] !== 11 ||
        calls != 1 || observed != 11) failed = 1;

    x = new;
    y = new;
    handles = '{x,y};
    handles = '{handles[1],handles[0]};
    if (handles[0] != y || handles[1] != x) failed = 1;
    handles = '{33{x}};
    if (handles.size() != 33 || handles[32] != x) failed = 1;

    if (failed) $display("FAILED");
    else $display("PASSED");
  end
endmodule
