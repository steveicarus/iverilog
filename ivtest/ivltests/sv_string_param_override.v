// Forward a string parameter and construct a filename in a parent scope.
module rom #(parameter string FILE = "default");
  localparam int N = FILE.len();
endmodule

module board #(parameter string DIR = "images/");
  localparam string NAME = "rom.hex";
  localparam string EMPTY = "";

  rom #(.FILE(EMPTY)) empty();
  rom #(.FILE(NAME)) direct();
  rom #(.FILE({DIR, NAME})) joined();
  rom #(.FILE({EMPTY, NAME})) bare();
endmodule

module test;
  board b();

  initial begin
    if (b.empty.N != 0)
      $display("FAILED: empty length %0d", b.empty.N);
    else if (b.direct.FILE != "rom.hex" || b.direct.N != 7)
      $display("FAILED: direct %s", b.direct.FILE);
    else if (b.joined.FILE != "images/rom.hex" || b.joined.N != 14)
      $display("FAILED: joined %s", b.joined.FILE);
    else if (b.bare.FILE != "rom.hex" || b.bare.N != 7)
      $display("FAILED: empty prefix %s", b.bare.FILE);
    else
      $display("PASSED");
  end
endmodule
