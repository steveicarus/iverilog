// The vvp extended argument -notimingchecks turns the timing checks off: no
// violation is reported and no notifier toggles. Delayed timing-check signals keep
// their delays, so a model behaves the same with and without the flag.
//
// Every leaf below is driven into one violation. Run without the flag,
// each notifier must toggle; run with it, none may. The test list passes
// +checks_off together with the flag, to tell this file what to expect. The notifiers start
// as X, and the first violation sets an X notifier to 1.
// Keep this fixture in Verilog-1995 syntax for the vlog95 round trip.
`timescale 1ns/1ps

module leaf_setup(CLK, D);
  input CLK, D;
  reg notifier;
  integer toggles;
  initial toggles = 0;
  always @(notifier) toggles = toggles + 1;
  specify $setup(D, posedge CLK, 2, notifier); endspecify
endmodule

module leaf_hold(CLK, D);
  input CLK, D;
  reg notifier;
  integer toggles;
  initial toggles = 0;
  always @(notifier) toggles = toggles + 1;
  specify $hold(posedge CLK, D, 2, notifier); endspecify
endmodule

module leaf_setuphold(CLK, D);
  input CLK, D;
  reg notifier;
  integer toggles;
  initial toggles = 0;
  always @(notifier) toggles = toggles + 1;
  specify $setuphold(posedge CLK, D, 2, 2, notifier); endspecify
endmodule

module leaf_recovery(CLK, RN);
  input CLK, RN;
  reg notifier;
  integer toggles;
  initial toggles = 0;
  always @(notifier) toggles = toggles + 1;
  specify $recovery(posedge RN, posedge CLK, 2, notifier); endspecify
endmodule

module leaf_removal(CLK, RN);
  input CLK, RN;
  reg notifier;
  integer toggles;
  initial toggles = 0;
  always @(notifier) toggles = toggles + 1;
  specify $removal(posedge RN, posedge CLK, 2, notifier); endspecify
endmodule

module leaf_recrem(CLK, RN);
  input CLK, RN;
  reg notifier;
  integer toggles;
  initial toggles = 0;
  always @(notifier) toggles = toggles + 1;
  specify $recrem(posedge RN, posedge CLK, 2, 2, notifier); endspecify
endmodule

module leaf_width(CLK);
  input CLK;
  reg notifier;
  integer toggles;
  initial toggles = 0;
  always @(notifier) toggles = toggles + 1;
  specify $width(posedge CLK, 4, 0, notifier); endspecify
endmodule

module leaf_period(CLK);
  input CLK;
  reg notifier;
  integer toggles;
  initial toggles = 0;
  always @(notifier) toggles = toggles + 1;
  specify $period(posedge CLK, 15, notifier); endspecify
endmodule

// A negative hold limit delays the data signal. The flop samples the
// delayed signals, so its output shows whether the delay is still there.
module leaf_delayed(CLK, D, Q);
  input CLK, D;
  output Q;
  reg Q;
  reg notifier;
  wire dCLK, dD;
  integer toggles;
  initial begin toggles = 0; Q = 1'b0; end
  always @(notifier) toggles = toggles + 1;
  always @(posedge dCLK) Q = dD;
  specify $setuphold(posedge CLK, D, 3, -1, notifier, , , dCLK, dD); endspecify
endmodule

module tb;
  reg CLK, D, RN, CLK2, D2;
  wire Q;
  integer failed, off;

  leaf_setup     u_setup(CLK, D);
  leaf_hold      u_hold(CLK, D);
  leaf_setuphold u_setuphold(CLK, D);
  leaf_recovery  u_recovery(CLK, RN);
  leaf_removal   u_removal(CLK, RN);
  leaf_recrem    u_recrem(CLK, RN);
  leaf_width     u_width(CLK);
  leaf_period    u_period(CLK);
  leaf_delayed   u_delayed(CLK2, D2, Q);

  task check_toggles;
    input [8*10:1] name;
    input integer toggles;
    begin
      if (off && toggles != 0) begin
        $display("FAILED: %0s notifier toggled %0d times with -notimingchecks",
                 name, toggles);
        failed = 1;
      end
      if (!off && toggles == 0) begin
        $display("FAILED: %0s notifier did not toggle", name);
        failed = 1;
      end
    end
  endtask

  initial begin
    failed = 0;
    off = $test$plusargs("checks_off");
    CLK = 0; D = 0; RN = 0; CLK2 = 0; D2 = 0;

    // D changes 1 before the clock edge and again 1 after it; RN rises 1
    // after it. The clock pulse is 3 wide.
    #9  D = 1;
    #1  CLK = 1;
    #1  D = 0; RN = 1;
    #2  CLK = 0;
    // RN rises 1 before the next clock edge, which comes 12 after the first.
    #5  RN = 0;
    #3  RN = 1;
    #1  CLK = 1;
    #5  CLK = 0;

    // D2 changes 0.5 before the clock edge, inside the hold limit of -1:
    // legal, and the flop must still capture the old value, 0.
    #10 D2 = 1;
    #0.5 CLK2 = 1;
    #5 if (Q !== 1'b0) begin
      $display("FAILED: delayed data was not delayed, Q=%b", Q);
      failed = 1;
    end
    CLK2 = 0;
    // Now D2 is stable long before the edge: the flop captures 1.
    #5 CLK2 = 1;
    #5 if (Q !== 1'b1) begin
      $display("FAILED: Q=%b, expected 1", Q);
      failed = 1;
    end

    check_toggles("setup",     u_setup.toggles);
    check_toggles("hold",      u_hold.toggles);
    check_toggles("setuphold", u_setuphold.toggles);
    check_toggles("recovery",  u_recovery.toggles);
    check_toggles("removal",   u_removal.toggles);
    check_toggles("recrem",    u_recrem.toggles);
    check_toggles("width",     u_width.toggles);
    check_toggles("period",    u_period.toggles);
    if (u_delayed.toggles != 0) begin
      $display("FAILED: the legal change of the delayed data was reported");
      failed = 1;
    end

    if (!failed) $display("PASSED");
  end
endmodule
