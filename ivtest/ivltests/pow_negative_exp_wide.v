// An integer power with a negative exponent when the base is wider than
// 32 bits, or becomes wider once an unsigned base is padded for a signed
// exponent (IEEE 1800-2023 table 11-4): a base of 0 gives x, a base of 1
// gives 1, a base of -1 gives 1 or -1, and any other base gives 0.

module test;

  reg signed [64:0] s65;
  reg [64:0] u65;
  reg signed [99:0] s100;
  reg [31:0] u32;
  reg [7:0] u8;
  reg signed [3:0] e;
  reg [64:0] r65;
  reg [99:0] r100;
  reg [31:0] r32;
  wire [64:0] ws65 = s65 ** e;
  wire [64:0] wu65 = u65 ** e;
  wire [99:0] ws100 = s100 ** e;
  wire [31:0] wu32 = u32 ** e;
  wire [31:0] wu8 = u8 ** e;
  reg failed = 0;

  task check(input [99:0] got, input [99:0] expected, input [8*32:1] msg);
    if (got !== expected) begin
      $display("FAILED: %0s: expected %h got %h", msg, expected, got);
      failed = 1;
    end
  endtask

  initial begin
    // A signed base of -1: an odd exponent gives -1, an even one gives 1.
    s65 = -1; s100 = -1; e = -1;
    r65 = s65 ** e; r100 = s100 ** e; #1;
    check(r65, {65{1'b1}}, "-1 ** -1, 65-bit");
    check(ws65, {65{1'b1}}, "-1 ** -1, 65-bit net");
    check(r100, {100{1'b1}}, "-1 ** -1, 100-bit");
    check(ws100, {100{1'b1}}, "-1 ** -1, 100-bit net");

    e = -2;
    r65 = s65 ** e; r100 = s100 ** e; #1;
    check(r65, 1, "-1 ** -2, 65-bit");
    check(ws65, 1, "-1 ** -2, 65-bit net");
    check(r100, 1, "-1 ** -2, 100-bit");
    check(ws100, 1, "-1 ** -2, 100-bit net");

    // A narrow signed -1 widened by the expression is still -1.
    e = -1;
    r65 = $signed(4'hF) ** e; #1;
    check(r65, {65{1'b1}}, "4-bit -1 ** -1, 65-bit");

    // An unsigned base with all bits set is not -1.
    u65 = {65{1'b1}}; e = -1;
    r65 = u65 ** e; #1;
    check(r65, 0, "all-ones unsigned ** -1");
    check(wu65, 0, "all-ones unsigned ** -1 net");

    // 0 and 1, also when the low 32 bits alone would look like 0 or 1.
    s65 = 0; u65 = 0; e = -1;
    r65 = s65 ** e; #1;
    check(r65, {65{1'bx}}, "0 ** -1, 65-bit");
    check(ws65, {65{1'bx}}, "0 ** -1, 65-bit net");
    check(wu65, {65{1'bx}}, "unsigned 0 ** -1 net");

    s65 = 1; u65 = 1;
    r65 = s65 ** e; #1;
    check(r65, 1, "1 ** -1, 65-bit");
    check(ws65, 1, "1 ** -1, 65-bit net");
    check(wu65, 1, "unsigned 1 ** -1 net");

    s65 = 65'h1_0000_0000; u65 = 65'h1_0000_0000;
    r65 = s65 ** e; #1;
    check(r65, 0, "2**32 ** -1");
    check(ws65, 0, "2**32 ** -1 net");
    check(wu65, 0, "unsigned 2**32 ** -1 net");

    s65 = 65'h1_0000_0001; u65 = 65'h1_0000_0001;
    r65 = s65 ** e; #1;
    check(r65, 0, "2**32+1 ** -1");
    check(ws65, 0, "2**32+1 ** -1 net");
    check(wu65, 0, "unsigned 2**32+1 ** -1 net");

    s65 = 65'h1_FFFF_FFFF;
    r65 = s65 ** e; #1;
    check(r65, 0, "2**33-1 ** -1");
    check(ws65, 0, "2**33-1 ** -1 net");

    // A 32-bit unsigned expression pads the base to 33 bits.
    u32 = 1; u8 = 1; e = -1;
    r32 = u32 ** e; #1;
    check(r32, 1, "32-bit 1 ** -1");
    check(wu32, 1, "32-bit 1 ** -1 net");
    check(wu8, 1, "8-bit 1 ** -1 in 32 bits");

    u32 = 0; u8 = 0;
    r32 = u32 ** e; #1;
    check(r32, {32{1'bx}}, "32-bit 0 ** -1");
    check(wu32, {32{1'bx}}, "32-bit 0 ** -1 net");
    check(wu8, {32{1'bx}}, "8-bit 0 ** -1 in 32 bits");

    u32 = 32'hFFFF_FFFF;
    r32 = u32 ** e; #1;
    check(r32, 0, "32-bit all-ones ** -1");
    check(wu32, 0, "32-bit all-ones ** -1 net");

    if (!failed) $display("PASSED");
  end

endmodule
