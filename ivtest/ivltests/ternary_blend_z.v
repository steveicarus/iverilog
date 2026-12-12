module test;
  localparam [15:0] A_VAL  = 16'b0000_1111_xxxx_zzzz;
  localparam [15:0] B_VAL  = 16'b01xz_01xz_01xz_01xz;
  localparam [15:0] BLEND  = 16'b0xxx_x1xx_xxxx_xxxx;
  localparam [15:0] SAME_A = 16'b0000_1111_xxxx_xxxx;

  function [15:0] f_mux;
    input sel;
    input [15:0] t;
    input [15:0] f;
    begin
      f_mux = sel ? t : f;
    end
  endfunction

  localparam [15:0] P_X = 1'bx ? A_VAL : B_VAL;
  localparam [15:0] P_Z = 1'bz ? A_VAL : B_VAL;
  localparam [15:0] P_1 = 1'b1 ? A_VAL : B_VAL;
  localparam [15:0] P_0 = 1'b0 ? A_VAL : B_VAL;

  localparam [15:0] F_X = f_mux(1'bx, A_VAL, B_VAL);
  localparam [15:0] F_Z = f_mux(1'bz, A_VAL, B_VAL);
  localparam [15:0] F_1 = f_mux(1'b1, A_VAL, B_VAL);
  localparam [15:0] F_0 = f_mux(1'b0, A_VAL, B_VAL);

  reg c, failed;
  reg [15:0] a, b, y_proc, y_imm, y_same_proc;
  wire [15:0] y_cont = c ? a : b;
  wire [15:0] y_same_cont = c ? a : a;

  always @(c or a or b) begin
    y_proc = c ? a : b;
    y_same_proc = c ? a : a;
  end

  task check;
    input [8*16-1:0] label;
    input [15:0] got;
    input [15:0] exp;
    begin
      if (got !== exp) begin
        $display("FAILED %0s: got %b expected %b", label, got, exp);
        failed = 1'b1;
      end
    end
  endtask

  initial begin
    failed = 1'b0;
    check("const x", P_X, BLEND);
    check("const z", P_Z, BLEND);
    check("const 1", P_1, A_VAL);
    check("const 0", P_0, B_VAL);
    check("cfunc x", F_X, BLEND);
    check("cfunc z", F_Z, BLEND);
    check("cfunc 1", F_1, A_VAL);
    check("cfunc 0", F_0, B_VAL);

    #1;
    a = A_VAL;
    b = B_VAL;

    c = 1'b0; y_imm = c ? a : b; #1;
    check("cont 0", y_cont, B_VAL);
    check("proc 0", y_proc, B_VAL);
    check("imm 0", y_imm, B_VAL);

    c = 1'b1; y_imm = c ? a : b; #1;
    check("cont 1", y_cont, A_VAL);
    check("proc 1", y_proc, A_VAL);
    check("imm 1", y_imm, A_VAL);

    c = 1'bx; y_imm = c ? a : b; #1;
    check("cont x", y_cont, BLEND);
    check("proc x", y_proc, BLEND);
    check("imm x", y_imm, BLEND);
    check("same cont x", y_same_cont, SAME_A);
    check("same proc x", y_same_proc, SAME_A);

    c = 1'bz; y_imm = c ? a : b; #1;
    check("cont z", y_cont, BLEND);
    check("proc z", y_proc, BLEND);
    check("imm z", y_imm, BLEND);

    if (!failed) $display("PASSED");
  end
endmodule
