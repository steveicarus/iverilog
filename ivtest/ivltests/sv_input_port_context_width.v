module port_context_pass #(parameter W = 4) (
  input wire [W-1:0] value,
  output wire [W-1:0] result
);
  assign result = value;
endmodule

module port_context_real(input wire real value, output wire real result);
  assign result = value;
endmodule

module test;
  reg [1:0] p, q;
  reg signed [1:0] a, b;
  wire [3:0] sum, negated, filled, signed_sum, mixed_sum, self_sized;
  wire [7:0] broadcast, split;
  wire [39:0] extended_x;
  wire real real_constant;

  port_context_pass u0(p + q, sum);
  port_context_pass u1(~p, negated);
  port_context_pass u2(p ^ '1, filled);
  port_context_pass u3(a + b, signed_sum);
  port_context_pass u4(a + q, mixed_sum);
  port_context_pass u5({~p}, self_sized);
  port_context_pass u6[1:0](4'hb, broadcast);
  port_context_pass u7[1:0](8'ha6, split);
  port_context_pass #(40) u8('hx0, extended_x);
  port_context_real u9(6'd45, real_constant);

  initial begin
    p = 2'b10;
    q = 2'b11;
    a = -1;
    b = -2;
    #1;
    if (sum !== 4'b0101 || negated !== 4'b1101 || filled !== 4'b1101 ||
        signed_sum !== 4'b1101 || mixed_sum !== 4'b0110 ||
        self_sized !== 4'b0001 || broadcast !== 8'hbb || split !== 8'ha6 ||
        extended_x !== {{36{1'bx}}, 4'b0} || real_constant != 45.0)
      $fatal(1, "Unexpected input port expression sizing");
    $display("PASSED");
  end
endmodule
