// Check that the actual arguments of output and inout arguments of
// functions that are not legal, or not supported, are reported.

module test;

  typedef enum logic [1:0] {A, B} e_t;

  function automatic int f(output int o);
    o = 3;
    return 1;
  endfunction

  function automatic int fe(output e_t o);
    o = B;
    return 1;
  endfunction

  function automatic int fio(inout e_t o);
    return 1;
  endfunction

  function automatic int fr(output real o);
    o = 1.5;
    return 1;
  endfunction

  class C;
    int p;
  endclass

  wire [31:0] w;
  int v, ca, z;
  logic [63:0] wide;
  const int k = 1;
  e_t ev;
  C c;

  task automatic t(ref int r);
    v = f(r);                        // a ref argument
  endtask

  assign ca = f(v);                  // continuous assignment
  initial begin
    v = f(w);                        // net
    v = f(5);                        // not a variable
    v = f(wide[31:0]);               // part select
    v = f(c.p);                      // class property
    v = f(k);                        // const
    v = f(ev);                       // int to enum
    v = fe(v);                       // enum to int is fine
    v = fio(v);                      // int to enum for an inout
    v = fr(v);                       // real to int
  end

endmodule
