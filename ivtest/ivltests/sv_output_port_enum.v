package p;
  typedef enum logic [2:0] {A = 3'd0, B = 3'd1} e_t;
endpackage

interface ifc;
  p::e_t st;
endinterface

module src_enum (output p::e_t o);
  assign o = p::B;
endmodule

module test;
  ifc i ();
  p::e_t v;
  logic [2:0] raw;

  src_enum u1 (.o(i.st));
  src_enum u2 (.o(v));
  src_enum u3 (.o(raw));

  initial begin
    #1;
    if (i.st !== p::B || v !== p::B || raw !== 3'd1) begin
      $display("FAILED: i.st=%0d v=%0d raw=%0d", i.st, v, raw);
    end else begin
      $display("PASSED");
    end
  end
endmodule
