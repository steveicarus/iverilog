// Check that the members of an interface port can still be read after the
// port is passed on to an instance (GitHub issue #1970).

interface tif;
  logic clk;
  logic v;
  modport dst (input clk, v);
endinterface

module child (tif.dst b, output logic o);
  assign o = b.v;
endmodule

module leaf (input logic c, output logic o);
  assign o = c;
endmodule

module mid (tif.dst a, output logic ko, output logic uo, output logic w,
            output logic seen);
  child k (.b(a), .o(ko));
  leaf  u (.c(a.clk), .o(uo));
  assign w = a.v;
  initial seen = 1'b0;
  always @(posedge a.clk) seen = 1'b1;
endmodule

module test;
  tif x ();
  logic ko, uo, w, seen;
  reg failed = 1'b0;

  assign x.v = 1'b1;
  initial begin
    x.clk = 1'b0;
    #1 x.clk = 1'b1;
  end

  mid m (.a(x), .ko(ko), .uo(uo), .w(w), .seen(seen));

  task check(input logic val, input string name);
    if (val !== 1'b1) begin
      $display("FAILED: %s = %b", name, val);
      failed = 1'b1;
    end
  endtask

  initial begin
    #2;
    check(ko, "ko");
    check(uo, "uo");
    check(w, "w");
    check(seen, "seen");
    if (!failed)
      $display("PASSED");
  end
endmodule
