// Check that an associative array with an enum index type does not match one
// with another index type (IEEE 1800-2017 7.9.9 and 7.9.10). The two enums
// have the same names and values, but are different types.

typedef enum {A0, A1} e1_t;

function automatic int by_in(input int m[e1_t]);
  return m.num();
endfunction

function automatic int by_ref(ref int m[e1_t]);
  return m.num();
endfunction

function automatic int by_out(output int m[e1_t]);
  m[A0] = 1;
  return 1;
endfunction

function automatic int by_inout(inout int m[e1_t]);
  return m.num();
endfunction

module test;
  typedef enum {A0, A1} e2_t;
  int a1[e1_t];
  int a2[e2_t];
  int ai[int];
  int aw[*];
  initial begin
    a1 = a2;
    a1 = ai;
    ai = a1;
    ai = aw;
    ai[0] = by_ref(a2);
    ai[1] = by_out(a2);
    ai[2] = by_inout(a2);
    ai[3] = by_in(a2);
    ai[4] = ai.first(int); // Not a variable.
  end
endmodule
