// SPDX-License-Identifier: GPL-2.0-or-later
module tb;
   reg clk, notifier;
   reg [1:0] d;
   wire dd;
   specify
      $setuphold(posedge clk, d[1], 1, 1, notifier,,,, dd);
      $setuphold(negedge clk, d[0], 1, 1, notifier,,,, dd);
   endspecify
endmodule
