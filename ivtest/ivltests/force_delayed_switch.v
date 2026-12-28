// Check that a forced strength net still drives a delayed switch control.
module test;
  wire ctl, data, out;
  pulldown (ctl);
  buf (data, 1'b1);
  tranif1 #2 pass (out, data, ctl);
  pulldown (weak0) (out);

  integer errors;
  task check;
    input control, expected;
    begin
      if ({ctl, out} !== {control, expected}) begin
        $display("At %0t expected ctl=%b out=%b, got ctl=%b out=%b",
                 $time, control, expected, ctl, out);
        errors = errors + 1;
      end
    end
  endtask

  initial begin
    errors = 0;
    #10 check(0, 0);
    force ctl = 1'b1;
    #1 check(1, 0);
    #2 check(1, 1);
    #7 release ctl;
    #1 check(0, 1);
    #2 check(0, 0);
    if (errors == 0) $display("PASSED");
  end
endmodule
