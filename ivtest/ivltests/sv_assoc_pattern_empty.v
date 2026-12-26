// Check that '{} and {} give an empty associative array, for a variable and
// a static property, and that elements can be inserted again afterwards. An
// associative array is not a legal target for {} (IEEE 1800-2017 10.10), but
// it is accepted as a way to empty the array.

class store;
  static int saa[string];
endclass

module test;

  bit failed = 1'b0;

  `define check(val, exp) do \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d). expected %0d, got %0d", `__LINE__, \
               (exp), (val)); \
      failed = 1'b1; \
    end \
  while (0)

  int aa[int] = '{};

  function automatic int num(int m[int]);
    return m.num();
  endfunction

  initial begin
    `check(aa.num(), 0);
    aa[3] = 30;
    aa[-1] = 10;
    store::saa["x"] = 1;
    store::saa["y"] = 2;
    `check(aa.num(), 2);
    `check(store::saa.num(), 2);

    aa = '{};
    store::saa = '{};
    `check(aa.num(), 0);
    `check(aa.exists(3), 0);
    `check(store::saa.num(), 0);
    `check(store::saa.exists("x"), 0);

    aa[3] = 31;
    store::saa["z"] = 5;
    `check(aa.num(), 1);
    `check(aa[3], 31);
    `check(store::saa.num(), 1);
    `check(store::saa["z"], 5);

    aa = {};
    store::saa = {};
    `check(aa.num(), 0);
    `check(aa.exists(3), 0);
    `check(store::saa.num(), 0);
    `check(store::saa.exists("z"), 0);

    aa[7] = 70;
    store::saa["w"] = 6;
    `check(aa.num(), 1);
    `check(aa[7], 70);
    `check(store::saa.num(), 1);
    `check(store::saa["w"], 6);
    `check(num('{}), 0);
    `check(num({}), 0);

    if (!failed) $display("PASSED");
  end

endmodule
