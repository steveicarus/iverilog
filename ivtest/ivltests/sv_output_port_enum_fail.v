package p;
  typedef enum logic [2:0] {A = 3'd0, B = 3'd1} e_t;
  typedef enum logic [2:0] {C = 3'd0, D = 3'd1} other_e_t;
endpackage

interface ifc;
  p::e_t st;
endinterface

module src_int (output logic [2:0] o);
  assign o = 3'd5;
endmodule

module src_other (output p::other_e_t o);
  assign o = p::C;
endmodule

module test;
  ifc i ();
  p::e_t v1, v2;
  src_int u1 (.o(i.st));
  src_int u2 (.o(v1));
  src_other u3 (.o(v2));
endmodule
