// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
module timed_cell;
  specparam BODY = 11;
  specify
    specparam BLOCK = 20;
  endspecify
endmodule

module tb;
  timed_cell by_name();
  timed_cell #(.BLOCK(7)) by_instance();
  defparam by_name.BODY = 9;
endmodule
