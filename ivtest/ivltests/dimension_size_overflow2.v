// Check that an array assignment pattern whose element type has an
// overflowing packed width gives a compile error instead of a compiler
// assertion (elab_expr.cc: p_wid > 0).

module test;
  localparam int unsigned W = 0;

  typedef logic [W-1:0] elem_t;

  localparam elem_t arr [2] = '{ 1, 2 };

  initial begin
    $display("%0d", arr[0]);
    $display("FAILED: this should not compile");
  end
endmodule
