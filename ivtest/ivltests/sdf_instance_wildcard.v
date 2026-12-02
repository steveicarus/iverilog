`timescale 1ps/1ps
module stage(input a,output y);
  buf (y,a);
  specify (a => y) = (0,0); endspecify
endmodule
module target(A,Z,Y);
  input A;
  output Z,Y;
  wire link;
  buf (Z,A);
  stage src(A,link), dst(link,Y);
  specify
    (A => Z) = (3,5);
    $width(posedge A,2);
  endspecify
endmodule
module other(A,Z,Y);
  input A;
  output Z,Y;
  wire link;
  buf (Z,A);
  stage src(A,link), dst(link,Y);
  specify
    (A => Z) = (13,17);
    $width(posedge A,2);
  endspecify
endmodule
module block(input a, output z,y);
  target nested(a,z,y);
endmodule
module region(input a, output z0,y0,z1,y1,z2,y2,z3,y3);
  target u(a,z0,y0), v(a,z1,y1);
  block child(a,z2,y2);
  other w(a,z3,y3);
endmodule
module tb;
  reg a;
  wire z0,y0,z1,y1,z2,y2,z3,y3,z4,y4;
  integer seen;
  region dut(a,z0,y0,z1,y1,z2,y2,z3,y3);
  target outside(a,z4,y4);

  task arrival;
    input value;
    input integer rise_delay,fall_delay;
    begin
      if ($time >= 100) begin
        if ((value !== 1'b0 && value !== 1'b1) ||
            $time != (value ? 100+rise_delay : 200+fall_delay)) begin
          $display("FAILED propagation %b at %0d expected %0d/%0d",value,$time,rise_delay,fall_delay);
          $finish(1);
        end
        seen = seen + 1;
      end
    end
  endtask
  always @(z0) arrival(z0,31,37);
  always @(y0) arrival(y0,6,6);
  always @(z1) arrival(z1,41,43);
  always @(y1) arrival(y1,6,6);
  always @(z2) arrival(z2,31,37);
  always @(y2) arrival(y2,6,6);
  always @(z3) arrival(z3,13,17);
  always @(y3) arrival(y3,0,0);
  always @(z4) arrival(z4,3,5);
  always @(y4) arrival(y4,0,0);
  initial begin
    seen=0;
    a=0;
`ifdef NAMED
    $sdf_annotate("ivltests/sdf_instance_named.sdf",dut);
`else
    $sdf_annotate("ivltests/sdf_instance_wildcard.sdf",dut);
`endif
    $audit_cells;
    #100 a=1;
    #100 a=0;
    #100 if (seen == 20) $display("PASSED");
    else $display("FAILED expected 20 observed transitions, saw %0d",seen);
    $finish(0);
  end
endmodule
