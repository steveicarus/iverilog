// Check that a variable with a continuous driver can be forced from code that
// is elaborated before the driver, such as a task (GitHub issue #1901).

module stim;
  // This module is elaborated before the instance that it forces.
  initial begin
    #10;
    force test.dut.q = 1'b0;
    #1 test.check(test.q, 1'b0);
    release test.dut.q;
    #1 test.check(test.q, 1'b1);
    test.finish;
  end
endmodule

module child(input logic a, output logic q, output logic [3:0] v);
  assign q = ~a;
  assign v = {4{a}};
endmodule

module array_child(output logic q [1:0]);
  assign q[0] = 1'b1;
  assign q[1] = 1'b0;
endmodule

module test;
  logic a = 1'b0;
  logic q;
  logic [3:0] v;
  logic arr [1:0];
  logic released;
  bit failed = 1'b0;

  stim stim();
  child dut(a, q, v);
  array_child array_dut(arr);
  assign released = ~a;

  task check(input logic [4:0] got, input logic [4:0] exp);
    if (got !== exp) begin
      $display("FAILED at %0t: expected %b, got %b", $time, exp, got);
      failed = 1'b1;
    end
  endtask

  task force_scalar;
    force dut.q = 1'b0;
    #1 check(q, 1'b0);
    release dut.q;
    #1 check(q, 1'b1);
  endtask

  task automatic force_concat;
    force {dut.q, dut.v[1:0]} = 3'b011;
    #1 check({q, v}, 5'b00011);
    release {dut.q, dut.v[1:0]};
    #1 check({q, v}, 5'b10000);
  endtask

  task force_array_word;
    force arr[0] = 1'b0;
    #1 check({arr[1], arr[0]}, 2'b00);
    release arr[0];
    #1 check({arr[1], arr[0]}, 2'b01);
  endtask

  task release_only;
    release released;
    #1 check(released, 1'b1);
  endtask

  task finish;
    if (!failed) $display("PASSED");
  endtask

  initial begin
    #1 check(q, 1'b1);
    force_scalar;
    force_concat;
    force_array_word;
    release_only;
  end
endmodule
