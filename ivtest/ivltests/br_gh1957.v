// Check that an instance in a generate block can take interface instances
// and interface ports of the enclosing module as actuals, and that their
// members can still be read in the generate block (GitHub issue #1957).

interface tif;
  logic v;
  modport src (output v);
  modport dst (input v);
endinterface

module leaf (tif.dst a, tif.src b);
  assign b.v = a.v;
endmodule

module leafp (tif a, tif b);
  assign b.v = a.v;
endmodule

module mid (tif.dst a, tif.src b);
  if (1) begin : g
    leaf u (.a(a), .b(b));
  end
endmodule

module test #(parameter bit EN = 1'b1, parameter int SEL = 1);
  tif x ();
  tif y1 ();
  tif y2 ();
  tif y3 ();
  tif y4 ();
  tif y5 ();
  tif y6 ();
  tif ys [2] ();

  logic w;
  reg failed = 1'b0;

  assign x.v = 1'b1;

  if (EN) begin : g1
    leaf u (.a(x), .b(y1));
    assign w = x.v;
  end

  if (EN) begin : g2
    if (SEL == 1) begin : n
      leaf u (.a(x), .b(y2));
    end
  end

  for (genvar i = 0; i < 2; i++) begin : g3
    leaf u (.a(x), .b(ys[i]));
  end

  case (SEL)
    0: begin : g4 leaf u (.a(y1), .b(y3)); end
    1: begin : g4 leaf u (.a(x), .b(y3)); end
  endcase

  if (EN) begin : g5
    leafp u (.a(x), .b(y4));
  end

  if (EN) leaf u6 (.a(x), .b(y5));

  mid m (.a(x), .b(y6));

  task check(input logic val, input string name);
    if (val !== 1'b1) begin
      $display("FAILED: %s = %b", name, val);
      failed = 1'b1;
    end
  endtask

  initial begin
    #1;
    check(y1.v, "y1.v");
    check(y2.v, "y2.v");
    check(ys[0].v, "ys[0].v");
    check(ys[1].v, "ys[1].v");
    check(y3.v, "y3.v");
    check(y4.v, "y4.v");
    check(y5.v, "y5.v");
    check(y6.v, "y6.v");
    check(w, "w");
    if (!failed)
      $display("PASSED");
  end
endmodule
