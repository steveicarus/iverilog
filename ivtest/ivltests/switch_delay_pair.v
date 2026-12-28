// Use distinct delays so vlog95 must emit a pair for each switch.
// Sample the active-low switches outside both possible delays (#1545).
module test;
  reg en;
  wire data, n, p, rn, rp;
  buf (data, 1'b1);
  tranif1  #(2, 4) a  (n,  data, en);
  tranif0  #(6, 8) b  (p,  data, en);
  rtranif1 #(2, 4) ra (rn, data, en);
  rtranif0 #(6, 8) rb (rp, data, en);

  integer errors;
  task check;
    input [3:0] expected;
    begin
      if ({n, p, rn, rp} !== expected) begin
        $display("At %0t expected %b, got %b", $time, expected, {n, p, rn, rp});
        errors = errors + 1;
      end
    end
  endtask

  initial begin
    errors = 0;
    en = 0;
    #10 check(4'bz1z1);
    en = 1;
    #1 check(4'bz1z1);
    #2 check(4'b1111);
    #6 check(4'b1z1z);
    #1 en = 0;
    #3 check(4'b1z1z);
    #2 check(4'bzzzz);
    #4 check(4'bz1z1);
    if (errors == 0) $display("PASSED");
  end
endmodule
