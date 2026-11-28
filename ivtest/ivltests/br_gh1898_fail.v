// Check that the uses of an event of a class that are not legal, or not
// supported, are reported.

module test;

  class C;
    event e;
    local event le;
    // An event can not be randomized.
    rand event re;
    randc event rce;
    C sub;
  endclass

  C o, p;
  C arr[2];
  event me;
  logic a;
  int i;

  initial begin
    // An event has no value.
    i = o.e;
    // Assignment of events is not supported.
    o.e = p.e;
    // An event has no edges.
    @(posedge o.e);
    // Not supported: a list of events with the event of an object.
    @(o.e or me);
    // Not supported: the non-blocking trigger.
    ->> o.e;
    // Not supported: the event control of a non-blocking assignment.
    a <= @(o.e) 1'b1;
    // Not supported: the event of an object that is a property.
    -> o.sub.e;
    @(o.sub.e);
    // Not supported: the event of an object in an array.
    -> arr[0].e;
    @(arr[0].e);
    // A local event is not accessible here.
    -> o.le;
    @(o.le);
    // An event can not be selected from.
    -> o.e[0];
    @(o.e[0]);
  end

endmodule
