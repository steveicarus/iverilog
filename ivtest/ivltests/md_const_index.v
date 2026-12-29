// SPDX-License-Identifier: GPL-2.0-or-later
// An invalid column cannot name a word in the next or previous row.
module test;
  reg [7:0] mem [0:1][1:0];
  reg [7:0] saved;
  integer row;
  initial begin
    mem[0][1] = 8'ha5;
    mem[1][0] = 8'h5a;
    row = 0;
    saved = mem[row][2];
    row = 1;
    mem[row][-1] = 0;
    if (saved !== 8'hxx || mem[0][1] !== 8'ha5 || mem[row][0] !== 8'h5a)
      $display("FAILED: read %h, row ends %h %h", saved, mem[0][1], mem[row][0]);
    else
      $display("PASSED");
  end
endmodule
