// Check wide (> 64 bit) procedural division where the top word of the
// divisor is small, e.g. an all-ones 65 bit divisor. This used to hang.

module test;

  reg [127:0] a128, q128;
  reg [127:0] b128;
  reg [131:0] a132, b132, q132;
  reg [199:0] a200, b200, q200;
  reg signed [127:0] sa128, sb128, sq128;
  reg failed;

  task check(input [199:0] got, input [199:0] exp);
    if (got !== exp) begin
      $display("FAILED: got %h, expected %h", got, exp);
      failed = 1'b1;
    end
  endtask

  initial begin
    failed = 1'b0;

    a128 = 128'h1234_5678_9abc_def0_1234_5678_9abc_def0;
    b128 = 65'h1_ffff_ffff_ffff_ffff;
    q128 = a128 / b128;
    check(q128, 128'h091a_2b3c_4d5e_6f78);

    a128 = {128{1'b1}};
    q128 = a128 / b128;
    check(q128, 128'h8000_0000_0000_0000);

    a128 = 128'hfedc_ba98_7654_3210_fedc_ba98_7654_3210;
    b128 = 128'h1_0000_0000_0000_0001;
    q128 = a128 / b128;
    check(q128, 128'hfedc_ba98_7654_3210);

    a132 = 132'h1_2345_6789_abcd_ef01_2345_6789_abcd_ef01;
    b132 = 72'hff_ffff_ffff_ffff_ffff;
    q132 = a132 / b132;
    check(q132, 132'h0123_4567_89ab_cdef);

    a200 = {200{1'b1}};
    b200 = 131'h4_0000_0000_0000_0000_0000_0000_0000_3039;
    q200 = a200 / b200;
    check(q200, 200'h3f_ffff_ffff_ffff_ffff);

    sa128 = -128'sh1234_5678_9abc_def0_1234_5678_9abc_def0;
    sb128 = 128'sh1_ffff_ffff_ffff_ffff;
    sq128 = sa128 / sb128;
    check({72'd0, sq128}, 128'hffff_ffff_ffff_ffff_f6e5_d4c3_b2a1_9088);

    if (!failed) $display("PASSED");
  end

endmodule
