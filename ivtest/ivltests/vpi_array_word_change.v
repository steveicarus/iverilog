// A write to a four-state memory word need not change its value.
module test;
  reg [64:0] mem [0:1];
  integer failed;

  task check_count;
    input integer expected;
    begin
      if (!$check_values(expected)) begin
        $display("FAILED at %0d, expected %0d callbacks", $time, expected);
        failed = 1;
      end
    end
  endtask

  initial begin
    mem[0] = 0;
    mem[1] = 0;
    failed = 0;
    $watch_value(mem[0]);

    #1 mem[0] = 0;
    #1 mem[1] = 1;
    #1 mem[0][64:63] = 0;
    #1 check_count(0);

    mem[0][64:63] = 2'bxz;
    #1 check_count(1);
    mem[0][64:63] = 2'bxz;
    #1 check_count(1);

    mem[0] = {2'bzx, 63'b0};
    #1 check_count(2);
    mem[0] = {2'bzx, 63'b0};
    #1 check_count(2);

    mem[0] = 1;
    mem[0] = 0;
    #1 check_count(4);
    if (!failed) $display("PASSED");
  end
endmodule
