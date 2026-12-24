// Check that a procedural assignment to a variable with a continuous driver is
// still an error when the variable is also forced (GitHub issue #1901).

module array_child(output logic q [1:0]);
  assign q[0] = 1'b1;
  assign q[1] = 1'b0;
endmodule

module test;
  logic assigned;
  logic elided;
  logic arr [1:0];

  assign assigned = 1'b0;
  assign elided = 1'b0;
  array_child array_dut(arr);

  task t;
    force assigned = 1'b1;
    release assigned;
    assigned = 1'b1;

    // The force and release are discarded, the assignment is not.
    repeat (0) begin
      force elided = 1'b1;
      release elided;
    end
    elided = 1'b1;

    force arr[0] = 1'b0;
    arr[0] = 1'b0;
  endtask

  initial begin
    t;
    $display("FAILED");
  end
endmodule
