// SPDX-License-Identifier: GPL-2.0-or-later
// Neither a fully driven vector nor a weakly driven slice should
// require a transparent concatenation in the VHDL target.
module partpv_synth(input [1:0] a, b, output [3:0] y, output [2:0] z);
   assign y[1:0] = a;
   assign y[3:2] = b;
   assign (weak1, weak0) z[1] = a[0];
endmodule
