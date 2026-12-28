// Copyright (c) 2026 Jerry Zhong
// SPDX-License-Identifier: GPL-2.0-or-later
module test;
  reg drive;
  wire peer, ctl, data, high_on, low_on;
  buf (peer, drive);
  tran (ctl, peer);
  buf (data, 1'b1);
  tranif1 (high_on, data, ctl);
  tranif0 (low_on, data, ctl);
  pulldown (weak0) (high_on), (low_on);

  integer errors;
  task check_switches;
    input expected;
    begin
      if ({ctl, high_on, low_on} !== {expected, expected, ~expected}) begin
        $display("At %0t expected control %b, got ctl=%b high_on=%b low_on=%b",
                 $time, expected, ctl, high_on, low_on);
        errors = errors + 1;
      end
    end
  endtask

  initial begin
    errors = 0;
    drive = 1;
    #1 check_switches(1);
    force ctl = 1;
    #1 drive = 0;
    #1 check_switches(1);
    release ctl;
    #1 check_switches(0);
    force ctl = 0;
    #1 drive = 1;
    #1 check_switches(0);
    release ctl;
    #1 check_switches(1);
    if (errors == 0) $display("PASSED");
    $finish;
  end
endmodule
