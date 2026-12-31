// Check that a type parameter used as the index type of an associative array
// is checked for each specialization. The type real is illegal (IEEE 1800-2017
// 7.8.5).

class pool #(type KEY = int, type T = int);
  static T m[KEY];
endclass

module test;
  initial begin
    pool#(int)::m[1] = 1;
    pool#(real)::m.delete();
    $display("FAILED");
  end
endmodule
