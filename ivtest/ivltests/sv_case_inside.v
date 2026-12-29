// Check the "case (expr) inside" statement (IEEE1800-2017 12.5.4).
module test;

  bit failed = 1'b0;
  integer calls = 0;
  logic [3:0] sel;
  logic [7:0] wide;
  logic [3:0] low, high;
  logic [1:0] kind;
  logic [3:0] dec_in;
  logic [2:0] dec_out;

  `define check(expr, value) \
    if ((expr) !== (value)) begin \
      $display("FAILED(%0d): `expr` is %b, expected %b", `__LINE__, expr, value); \
      failed = 1'b1; \
    end

  function automatic logic [3:0] next_sel(input logic [3:0] value);
    calls = calls + 1;
    return value;
  endfunction

  // Changes the selector variable while the items are evaluated.
  function automatic logic [3:0] bump_sel(input logic [3:0] value);
    sel = sel + 4'd1;
    return value;
  endfunction

  function automatic integer classify(input logic [3:0] value);
    case (value) inside
      [4'd0:4'd3]:        classify = 0;
      4'd4, 4'd6, 4'd8:   classify = 1;
      [4'd5:4'd9]:        classify = 2;
      4'b11?1:            classify = 3;
      default:            classify = 4;
    endcase
  endfunction

  // The selector is not a plain name, so it is evaluated into a
  // temporary inside an automatic function.
  function automatic integer depth(input integer n);
    case (n - 1) inside
      [-100:-1]: depth = 0;
      default:   depth = 1 + depth(n - 1);
    endcase
  endfunction

  always_comb begin
    case (dec_in) inside
      [4'd0:4'd7]:   dec_out = 3'd1;
      4'b1?00:       dec_out = 3'd2;
      [low:high]:    dec_out = 3'd3;
      default        dec_out = 3'd4;
    endcase
  end

  initial begin
    // Values, lists, ranges, wildcard members and the default item.
    `check(classify(4'd2), 0)
    `check(classify(4'd6), 1)
    `check(classify(4'd7), 2)
    `check(classify(4'd9), 2)
    `check(classify(4'd13), 3)
    `check(classify(4'd15), 3)
    `check(classify(4'd10), 4)
    `check(classify(4'bx010), 4)

    // The first matching item is taken.
    sel = 4'd8;
    case (sel) inside
      [4'd6:4'd10]: kind = 2'd1;
      4'd8:         kind = 2'd2;
      default:      kind = 2'd3;
    endcase
    `check(kind, 2'd1)

    // The selector is evaluated exactly once.
    calls = 0;
    case (next_sel(4'd12)) inside
      4'd1:          kind = 2'd1;
      [4'd2:4'd5]:   kind = 2'd2;
      4'd12, 4'd13:  kind = 2'd3;
      default:       kind = 2'd0;
    endcase
    `check(kind, 2'd3)
    `check(calls, 1)

    calls = 0;
    case (next_sel(4'd15)) inside
      4'd1:     kind = 2'd1;
      4'd2:     kind = 2'd2;
      default:  kind = 2'd0;
    endcase
    `check(kind, 2'd0)
    `check(calls, 1)

    // The selector value is taken before any item is evaluated.
    sel = 4'd5;
    case (sel) inside
      bump_sel(4'd1): kind = 2'd1;
      4'd6:           kind = 2'd2;
      4'd5:           kind = 2'd3;
      default:        kind = 2'd0;
    endcase
    `check(kind, 2'd3)
    `check(sel, 4'd6)

    // Bit selects and expressions as selectors.
    wide = 8'hA5;
    case (wide[7:4]) inside
      [4'd8:4'd11]: kind = 2'd1;
      default:      kind = 2'd0;
    endcase
    `check(kind, 2'd1)

    case (wide[3:0] + 4'd1) inside
      4'd6:    kind = 2'd2;
      default: kind = 2'd0;
    endcase
    `check(kind, 2'd2)

    // An X in the selector matches no item.
    sel = 4'b10x0;
    case (sel) inside
      4'b1000:      kind = 2'd1;
      [4'd0:4'd15]: kind = 2'd2;
      default:      kind = 2'd3;
    endcase
    `check(kind, 2'd3)

    // An X in an item is a don't care, as for the inside operator.
    case (sel) inside
      4'b10x1:  kind = 2'd1;
      4'b1xxx:  kind = 2'd2;
      default:  kind = 2'd3;
    endcase
    `check(kind, 2'd2)

    // Signed ranges follow the signedness of the operands.
    case (4'sb1110) inside
      [-4'sd3:4'sd1]: kind = 2'd1;
      default:        kind = 2'd0;
    endcase
    `check(kind, 2'd1)

    // unique and priority qualifiers.
    sel = 4'd3;
    unique case (sel) inside
      [4'd0:4'd2]: kind = 2'd1;
      [4'd3:4'd5]: kind = 2'd2;
      default:     kind = 2'd3;
    endcase
    `check(kind, 2'd2)

    priority case (sel) inside
      [4'd0:4'd9]: kind = 2'd1;
      4'd3:        kind = 2'd2;
    endcase
    `check(kind, 2'd1)

    `check(depth(5), 5)

    // A combinational decoder with variable range bounds.
    low = 4'd10;
    high = 4'd11;
    dec_in = 4'd5;
    #1 `check(dec_out, 3'd1)
    dec_in = 4'd12;
    #1 `check(dec_out, 3'd2)
    dec_in = 4'd11;
    #1 `check(dec_out, 3'd3)
    dec_in = 4'd13;
    #1 `check(dec_out, 3'd4)
    high = 4'd13;
    #1 `check(dec_out, 3'd3)

    if (!failed)
      $display("PASSED");
  end

endmodule
