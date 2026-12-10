`timescale 1ps/1ps
module unit(input C, input [-1:0] D, output reg sa, sb, ha, hb);
  initial begin sa=0;sb=0;ha=0;hb=0;end
  specify
    $setup(posedge D[-1],posedge C,2,sa);
    $setup(posedge D[0],posedge C,2,sb);
    $hold(posedge C,posedge D[-1],2,ha);
    $hold(posedge C,posedge D[0],2,hb);
  endspecify
endmodule
module top;
  reg c;reg [-1:0] d;wire sa,sb,ha,hb;
  unit u(c,d,sa,sb,ha,hb);
  integer errors;
  initial begin
    errors=0;
    c=0;d=0;$sdf_annotate("ivltests/sdf_tchk_data_bit.sdf",u);
    #95 d=3; #5 c=1; #1;
    if ({sa,sb,ha,hb} !== 4'b1000) begin
      $display("FAILED: setup selected the wrong bit, got %b at %0t", {sa,sb,ha,hb}, $time);
      errors=errors+1;
    end
    #20 c=0;d=0;#79 c=1;#5 d=3;#1;
    if ({sa,sb,ha,hb} !== 4'b1010) begin
      $display("FAILED: hold selected the wrong bit, got %b at %0t", {sa,sb,ha,hb}, $time);
      errors=errors+1;
    end
    #20 c=0;d=0;#79 c=1;#1 d[0]=1;#1;
    if ({sa,sb,ha,hb} !== 4'b1011) begin
      $display("FAILED: neighbor must still execute at its HDL limit, got %b at %0t", {sa,sb,ha,hb}, $time);
      errors=errors+1;
    end
    if (errors==0) $display("PASSED");
    $finish(0);
  end
endmodule
