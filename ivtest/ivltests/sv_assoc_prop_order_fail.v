// The ordering methods do not apply to associative arrays (IEEE1800-2017
// 7.12.2), also when the array is a class property. Methods that
// associative arrays do not have are errors.

module test;
  class C;
    int aa[string];
    static int sa[string];
    function void f();
      aa.sort();
      aa.rsort();
    endfunction
  endclass

  C c;

  initial begin
    c = new;
    c.aa.sort();
    c.sa.reverse();
    c.sa.shuffle();
    c.aa.rsort();
    c.sa.sort() with (item);
    c.sa.min();
    c.sa.foo();
  end
endmodule
