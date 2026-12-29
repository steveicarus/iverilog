module test;
  function automatic logic constant_inside(input logic [3:0] arg);
    constant_inside = arg inside {4'b1?10, [4'd8:4'd12]};
  endfunction

  localparam BIT_MATCH = 4'd10 inside {[4'd8:4'd12]};
  localparam FUNCTION_MATCH = constant_inside(4'd10);
  logic [3:0] value;
  logic [3:0] low_bound, high_bound;
  wire continuous_match = value inside {4'b1?01, [low_bound:high_bound]};
  logic result;
  logic signed [7:0] signed_value;
  logic [7:0] unsigned_value;
  integer calls;

  function automatic logic [3:0] next_value;
    begin
      calls = calls + 1;
      next_value = 4'd1;
    end
  endfunction

  initial begin
    if (!BIT_MATCH)
      $fatal(1, "constant expression");
    if (!FUNCTION_MATCH)
      $fatal(1, "constant function");
    if (!(1'b1 || 1'b0 inside {1'b0}))
      $fatal(1, "operator precedence");

    value = 4'b1010;
    if (!(value inside {4'b0010, 4'b?010, [4'b1000:4'b1100]}))
      $fatal(1, "literal, wildcard, and range members");

    value = 4'b1x10;
    result = value inside {4'b1010};
    if (result !== 1'bx)
      $fatal(1, "unknown tested value");
    if (!(value inside {4'b1?10}))
      $fatal(1, "wildcard value member");
    if (!(value inside {4'b1z10}))
      $fatal(1, "Z wildcard member");

    value = 4'b1010;
    if (value inside {4'b1000, [4'b1110:4'b0001]})
      $fatal(1, "reversed range");
    value = 4'd1;
    result = value inside {[4'bxxxx:4'd2]};
    if (result !== 1'bx)
      $fatal(1, "unknown range bound");

    low_bound = 4'd9;
    high_bound = 4'd11;
    value = 4'd10;
    if (!(value inside {[low_bound:high_bound]}))
      $fatal(1, "variable range bounds");
    value = 4'd11;
    #1;
    if (continuous_match !== 1'b1)
      $fatal(1, "continuous range match");
    high_bound = 4'd10;
    #1;
    if (continuous_match !== 1'b0)
      $fatal(1, "continuous range bound change");
    value = 4'd10;
    #1;
    if (continuous_match !== 1'b1)
      $fatal(1, "continuous range endpoint");
    value = 4'd7;
    #1;
    if (continuous_match !== 1'b0)
      $fatal(1, "continuous range miss");
    value = 4'b1x01;
    #1;
    if (continuous_match !== 1'b1)
      $fatal(1, "continuous wildcard match");

    signed_value = -1;
    if (!(signed_value inside {[-2:0]}))
      $fatal(1, "signed range");
    if (!(signed_value inside {16'shffff, 32'd0}))
      $fatal(1, "signed expression with mixed-width set members");
    unsigned_value = 8'hff;
    if (unsigned_value inside {[-2:0]})
      $fatal(1, "mixed signed and unsigned range");

    calls = 0;
    if (next_value() inside {4'd2, 4'd3})
      $fatal(1, "function result");
    if (calls != 1)
      $fatal(1, "tested expression evaluated more than once");

    $display("PASSED");
  end
endmodule
