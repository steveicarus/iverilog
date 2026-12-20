// Check that a member select of a parameter that has no such member gives
// a compile error instead of a compiler assertion (GitHub issue #1969).

module test;
  typedef struct packed { logic [7:0] hdr; logic [11:0] data; } cred_t;

  localparam int I = 5;
  localparam cred_t P = {8'd8, 12'd5};
  localparam cred_t [1:0] A = {P, P};

  initial begin
    $display("%0d", I.hdr);
    $display("%0d", P.nope);
    $display("%0d", A.hdr);
    $display("FAILED: this should not compile");
  end
endmodule
