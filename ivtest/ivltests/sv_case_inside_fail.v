// IEEE1800-2017 12.5.4: casex and casez may not be used with inside.
module test;

  logic [3:0] sel;
  logic flag;

  initial begin
    casex (sel) inside
      4'd1:    flag = 1'b1;
      default: flag = 1'b0;
    endcase
    casez (sel) inside
      4'd1:    flag = 1'b1;
      default: flag = 1'b0;
    endcase
  end

endmodule
