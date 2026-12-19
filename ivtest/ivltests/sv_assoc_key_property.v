// The traversal methods read and write a class property used as the key.
module test;
  int a[int];
  int names[string];

  class C;
    int key;
    string name;
    longint wide;
    logic signed [7:0] narrow;
    static int shared;

    function int advance();
      return a.next(this.key);
    endfunction
  endclass

  C c;
  int r;
  bit failed = 0;

  task check(input string what, input bit ok);
    if (!ok) begin
      $display("FAILED: %s", what);
      failed = 1;
    end
  endtask

  task automatic advance_ref(ref int k);
    r = a.next(k);
  endtask

  initial begin
    int k;
    c = new;
    a[-5] = 1; a[0] = 2; a[300] = 3;

    r = a.first(c.key);
    check("first", r === 1 && c.key === -5);
    r = a.next(c.key);
    check("next", r === 1 && c.key === 0);
    r = a.last(c.key);
    check("last", r === 1 && c.key === 300);
    r = a.next(c.key);
    check("next at end", r === 0 && c.key === 300);
    r = a.prev(c.key);
    check("prev", r === 1 && c.key === 0);
    r = c.advance();
    check("next(this.key)", r === 1 && c.key === 300);

    // Sign extend on input and output, truncate a narrow result, and
    // preserve all the high bits of a wide key if there is no next key.
    c.narrow = -5;
    r = a.next(c.narrow);
    check("next(narrow)", r === -1 && c.narrow === 0);
    r = a.last(c.narrow);
    check("last(narrow)", r === -1 && c.narrow === 44);
    r = a.first(c.wide);
    check("first(wide)", r === 1 && c.wide === -5);
    c.wide = 64'sh1_0000_012c;
    r = a.next(c.wide);
    check("next(wide) at end", r === 0 && c.wide === 64'sh1_0000_012c);

    names["pear"] = 1; names["fig"] = 2;
    r = names.first(c.name);
    check("first(string)", r === 1 && c.name == "fig");
    r = names.next(c.name);
    check("next(string)", r === 1 && c.name == "pear");
    r = names.next(c.name);
    check("next(string) at end", r === 0 && c.name == "pear");

    r = a.first(k);
    check("local", r === 1 && k === -5);
    advance_ref(k);
    check("ref formal", r === 1 && k === 0);
    r = a.last(C::shared);
    check("static property", r === 1 && C::shared === 300);

    if (!failed) $display("PASSED");
  end
endmodule
