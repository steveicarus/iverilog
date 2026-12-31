// Check that an associative array with an enum index type that is written in
// the dimension can not be assigned from one with an int index type
// (IEEE 1800-2017 7.9.9).

module test;
  int ae[enum {A0, A1}];
  int ai[int];
  initial ae = ai;
endmodule
