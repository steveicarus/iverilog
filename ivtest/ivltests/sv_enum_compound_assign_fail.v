// Check that operator assignments and increment/decrement operators,
// whose results are not of the enumeration type, are rejected when they
// write an enumeration variable (IEEE 1800-2017 6.19.3 and 6.19.4).

module test;

  typedef enum logic [1:0] { A, B, C, D } e_t;

  class cls;
    e_t prop;
  endclass

  e_t val;
  e_t arr[2];
  int i;
  cls obj;

  initial begin
    val += 1;
    val -= B;
    val |= C;
    val <<= 1;
    val++;
    --val;
    i = val++;
    i = --val;
    arr[0] += 1;
    obj.prop++;
  end

endmodule
