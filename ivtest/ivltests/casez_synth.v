// Check that synthesized casez treats only Z as a wildcard in either operand.

module test;
  reg [1:0] sel, in;
  reg [1:0] out;
  reg failed;

  (* ivl_combinational *)
  always @* begin
    casez (sel)
      2'b0?: out = 2'b10;
      2'b1x: out = 2'b11;
      2'b10: out = in[0];
      2'b11: out = in[1];
      default: out = 2'bxx;
    endcase
  end

  `define check(val, exp) \
    if (val !== exp) begin \
      $display("FAILED(%0d). '%s' expected %b, got %b", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end

  (* ivl_synthesis_off *)
  initial begin
    failed = 1'b0;
    in = 2'b10;

    sel = 2'b00;
    #1;
    `check(out, 2'b10);

    sel = 2'b01;
    #1;
    `check(out, 2'b10);

    sel = 2'b10;
    #1;
    `check(out, 2'b00);

    sel = 2'b11;
    #1;
    `check(out, 2'b01);

    sel = 2'b0x;
    #1;
    `check(out, 2'b10);

    sel = 2'b0z;
    #1;
    `check(out, 2'b10);

    sel = 2'b1x;
    #1;
    `check(out, 2'b11);

    sel = 2'b1z;
    #1;
    `check(out, 2'b11);

    sel = 2'bx0;
    #1;
    `check(out, 2'bxx);

    sel = 2'bx1;
    #1;
    `check(out, 2'bxx);

    sel = 2'bxx;
    #1;
    `check(out, 2'bxx);

    sel = 2'bxz;
    #1;
    `check(out, 2'bxx);

    sel = 2'bz0;
    #1;
    `check(out, 2'b10);

    sel = 2'bz1;
    #1;
    `check(out, 2'b10);

    sel = 2'bzx;
    #1;
    `check(out, 2'b10);

    sel = 2'bzz;
    #1;
    `check(out, 2'b10);

    if (!failed) begin
      $display("PASSED");
    end
  end
endmodule
