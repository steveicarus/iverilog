// The values alone cannot show whether an unrelated bit woke the block.
module test;
  logic [7:0] d = 0;
  logic [2:0] part;
  logic bit_out;
  time comb_at, latch_at, func_at;
  logic [3:0] from_func, unused;

  function [3:0] low(input logic [7:0] arg);
    low = arg[3:0];
  endfunction

  always_comb begin
    from_func = low(d);
    func_at = $time;
  end

  always_comb begin
    part = d[4:2];
    comb_at = $time;
  end

  always_latch begin
    if (d[6]) bit_out = 1;
    latch_at = $time;
  end

  initial begin
    #1 if (comb_at !== 0 || latch_at !== 0) begin
      $display("FAILED: missing time-zero trigger");
      $finish;
    end
    d[7] = 1;
    #1 if (comb_at !== 0 || latch_at !== 0) begin
      $display("FAILED: unselected bit triggered a block");
      $finish;
    end
    d[2] = 1;
    #1 if (part !== 3'b001 || comb_at !== 2 || latch_at !== 0) begin
      $display("FAILED: part select");
      $finish;
    end
    d[6] = 1;
    #1 if (bit_out !== 1 || latch_at !== 3 || comb_at !== 2) begin
      $display("FAILED: bit select");
      $finish;
    end
    // Calling the function elsewhere changes its static input port.
    // The port itself must not be in the caller's sensitivity list.
    unused = low(8'hff);
    #1 if (func_at !== 3 || from_func !== 4'b0100) begin
      $display("FAILED: sensitive to a function input port");
      $finish;
    end
    $display("PASSED");
  end
endmodule
