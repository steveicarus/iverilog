`timescale 1ps/1ps

module delay_buf(input a, output z);
  buf (z, a);
  specify
    (a => z) = (1, 1);
  endspecify
endmodule

module pair(input a, output z, child_z);
  // An empty INSTANCE would select the matching path here instead.
  buf (z, a);
  delay_buf m(a, child_z);
  specify
    (a => z) = (3, 3);
  endspecify
endmodule

module top;
  reg a;
  wire z, child_z;
  time outer_rise, child_rise;
  integer errors = 0;

  pair dut(a, z, child_z);

  always @(posedge z) outer_rise = $time;
  always @(posedge child_z) child_rise = $time;

  initial begin
    a = 0;
    $sdf_annotate("ivltests/sdf_single_m.sdf", dut);
    #50 a = 1;
    #30;
    if (outer_rise !== 53) begin
      $display("dut.z rose at %0d, expected 53", outer_rise);
      errors = errors + 1;
    end
    if (child_rise !== 67) begin
      $display("dut.m.z rose at %0d, expected 67", child_rise);
      errors = errors + 1;
    end
    if (errors == 0) $display("PASSED");
  end
endmodule
