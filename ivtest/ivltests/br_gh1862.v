// Check that a character of the return string of a function can be written
// through the function name.

module test;

  bit failed = 1'b0;

  `define check(val, exp) \
    begin \
      string got; \
      got = val; \
      if (got != exp) begin \
        $display("FAILED(%0d): got \"%s\", expected \"%s\"", `__LINE__, got, exp); \
        failed = 1'b1; \
      end \
    end

  // A static function.
  function string make_static(string s);
    make_static = s;
    make_static[0] = "X";
  endfunction

  // The index is a variable.
  function automatic string make(string s, int idx, byte c);
    make = s;
    make[idx] = c;
  endfunction

  function automatic string make_undef(string s);
    logic [31:0] idx = 'x;
    make_undef = s;
    make_undef[idx] = "X";
    make_undef[2] = "Z";
  endfunction

  // The current value of the character is used.
  function automatic string make_op(string s);
    make_op = s;
    make_op[0] += 1;
    make_op[1] = make_op[0];
  endfunction

  function automatic string make_concat(string s);
    make_concat = s;
    {make_concat[0], make_concat[2]} = "XZ";
  endfunction

  // Write from a named block, and to the return value of each call.
  function automatic string make_rec(string s, int n);
    make_rec = s;
    begin : blk
      int k;
      k = n;
      make_rec[k] = "-";
    end
    if (n > 0) make_rec = make_rec(make_rec, n - 1);
  endfunction

  class C;
    function string make();
      make = " ";
      make[0] = 8'h41;
    endfunction
  endclass

  C c;

  initial begin
    c = new;

    `check(c.make(), "A")
    `check(make_static("abc"), "Xbc")
    `check(make("abc", 0, "X"), "Xbc")
    `check(make("abc", 2, "X"), "abX")

    // These writes have no effect.
    `check(make("abc", 3, "X"), "abc")
    `check(make("abc", -1, "X"), "abc")
    `check(make("abc", 1, 8'h00), "abc")
    `check(make("", 0, "X"), "")
    `check(make_undef("abc"), "abZ")

    `check(make_op("abc"), "bbc")
    `check(make_concat("abc"), "XbZ")
    `check(make_rec("abcd", 2), "---d")

    if (!failed) $display("PASSED");
  end

endmodule
