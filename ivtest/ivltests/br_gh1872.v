// Check that a constructor can return early without a value.

module test;

  class C;
    integer value = 7;

    function new(input integer arg);
      if (arg < 0) begin
        return;
      end
      value = arg;
    endfunction
  endclass

  C obj;
  reg failed;

  `define check(val, exp) \
    if (val !== exp) begin \
      $display("FAILED(%0d). '%s' expected %0d, got %0d", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end

  initial begin
    failed = 1'b0;

    obj = new(3);
    `check(obj.value, 3);

    obj = new(-2);
    `check(obj.value, 7);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
