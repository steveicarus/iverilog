`timescale 1ps/1ps
module distinct_delays(input A, output Y);
  buf (Y,A);
  specify
    (A => Y) = (11,13,17,19,23,29,31,37,41,43,47,53);
  endspecify
endmodule

module top;
  reg a;
  wire empty_out, max_out, zero_out, reference_out, pair_out;
  distinct_delays empty_pair(a,empty_out), missing_max(a,max_out),
                  write_zero(a,zero_out), reference(a,reference_out), rewrite_pair(a,pair_out);

  reg [31:0] events[0:4];
  integer i, errors;
  task observe;
    input integer id;
    input value;
    input integer at_x, at_one, at_zero;
    integer wanted;
    reg wanted_value;
    begin
      if ($time >= 100) begin
        case (events[id])
          0: begin wanted = at_x;    wanted_value = 1'bx; end
          1: begin wanted = at_one;  wanted_value = 1; end
          2: begin wanted = at_zero; wanted_value = 0; end
          default: begin wanted = -1; wanted_value = 1'bx; end
        endcase
        if ($time != wanted || value !== wanted_value) begin
          $display("FAIL instance %0d event %0d: got %b at %0t, expected %b at %0d",
                   id,events[id],value,$time,wanted_value,wanted);
          errors = errors + 1;
        end
        events[id] = events[id] + 1;
      end
    end
  endtask

  // Expected pin times for 0->X, X->1 and 1->0, respectively.
  always @(empty_out)     observe(0, empty_out,     131, 237, 313);
  always @(max_out)       observe(1, max_out,       131, 237, 313);
  always @(zero_out)      observe(2, zero_out,      100, 200, 300);
  always @(reference_out) observe(3, reference_out, 131, 237, 313);
  always @(pair_out)      observe(4, pair_out,      111, 211, 313);
  initial begin
    errors=0;
    for (i=0; i<5; i=i+1) events[i]=0;
    a=0;
    $sdf_annotate("ivltests/sdf_iopath_empty.sdf",top);
    #100 a=1'bx;
    #100 a=1;
    #100 a=0;
    #100;
    for (i=0; i<5; i=i+1)
      if (events[i] != 3) begin
        $display("FAIL instance %0d: received %0d events",i,events[i]);
        errors=errors+1;
      end
    if (errors == 0) $display("PASSED");
    $finish(0);
  end
endmodule
