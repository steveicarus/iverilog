// A variable select reads the upper bits of the same net it drives.
// A later load must see the same low bit as the assembled net.
module test;
  reg [1:0] data;
  reg sel;
  wire [2:0] bus;
  wire q;

  assign bus[0] = bus[1 + sel];
  assign bus[2:1] = data;
  assign q = bus[0];

  task check;
    input [2:0] expected;
    begin
      if (bus !== expected || q !== expected[0]) begin
        $display("FAILED: expected %b, got bus=%b q=%b", expected, bus, q);
        $finish;
      end
    end
  endtask

  initial begin
    data = 2'b11;
    sel = 0;
    #1 check(3'b111);

    // The old and new selected bits are both 1, even though data[0] falls.
    data <= 2'b10;
    sel <= 1;
    #1 check(3'b101);

    sel <= 0;
    #1 check(3'b100);
    $display("PASSED");
  end
endmodule
