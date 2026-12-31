// Check that a class is not supported yet as the index type of an associative
// array, and that (T), +T and (int) are not an index type. Also check the index
// type in the prototype of an extern method, and that a class property, an
// inherited name or a generate block hides a type.

typedef int T;
typedef bit Q;
typedef int L;
typedef bit [3:0] F;
typedef enum {A0, A1} e_t;

class some_class;
endclass

class B;
  typedef int S;
endclass

class C extends B;
  int T;
  int A[T]; // The property hides the type.
  extern function void f(int m[e_t]);
  int Q;
  static int S;
  local static int L;
  function int F();
    return 1;
  endfunction
endclass

class D extends C;
  int B[T];
  int E[S]; // The static property hides the type in the class B.
  int F1[Q[3:0]];
  int F2[F[1:0]];
  int G[L]; // Not accessible, but it still hides the type.
endclass

function void C::f(int m[int]);
endfunction

module test;
  int a[(T)];
  int b[+T];
  int c[some_class];
  int d[(int)];
  int e[D::T];
  for (genvar i = 0; i < 2; i = i + 1) begin : Q
  end
  int f[Q];
  task automatic t;
    int x;
  endtask
  int g[t.x]; // The same number of errors as for g[t.x:0].
endmodule
