// Check calling a static method through a type parameter, T::f(). The default
// value of the parameter is not a class, so the default specialization is not
// valid, but it is not used either.
class R #(type T = int);
  static string last = "none";
  function string tag_of_t();
    return T::tag();
  endfunction
  static function string static_tag_of_t();
    return T::tag();
  endfunction
  task run();
    T::note();
    last = T::tag();
  endtask
endclass

// The default specialization of this class refers to the one of R.
class D #(type T = int) extends R #(T);
  R #(T) r;
endclass

class A;
  static int notes = 0;
  static function string tag();
    return "A";
  endfunction
  static task note();
    notes += 1;
  endtask
endclass

// The default specializations of S2 and S4 are used, S4 only by a method of
// another specialization. Static properties are initialized in class order.
class S1;
  static int x = 5;
endclass
class S2 #(type T = int);
  static int x = S1::x + 1;
  T t;
  function new(T i);
    t = i;
  endfunction
  static function int add(T a);
    return a + 1;
  endfunction
  function int sum(T a);
    return a + t + x;
  endfunction
endclass
class S3;
  static int x = S2#()::x + 1;
endclass
class S4 #(type T = int);
  static int x = S3::x + 1;
endclass
class S5 #(type T = int);
  static function int get();
    return S4#()::x;
  endfunction
endclass

module test;
  int in = 1;
  int y_scope, y_object, y_new, y_other;
  R #(A) r = new;
  D #(A) d = new;
  S2 s = new(10);
  bit failed = 0;

  function automatic int make(int a);
    S2 obj = new(a);
    return obj.sum(in);
  endfunction

  // The bodies of the methods are needed to find the inputs.
  always_comb y_scope = S2#()::add(in);
  always_comb y_object = s.sum(in);
  always_comb y_new = make(2);
  always_comb y_other = S2#(byte)::add(in);

  initial begin
    if (r.tag_of_t() != "A" || d.tag_of_t() != "A") failed = 1;
    if (R#(A)::static_tag_of_t() != "A") failed = 1;
    r.run();
    if (A::notes != 1 || r.last != "A") failed = 1;

    if (S2#()::x != 6 || S3::x != 7 || S5#(A)::get() != 8) failed = 1;

    #1 in = 3;
    #1 if (y_scope != 4 || y_object != 19 || y_new != 11) failed = 1;
    if (y_other != 4) failed = 1;

    if (failed)
      $display("FAILED");
    else
      $display("PASSED");
  end
endmodule
