// Check that a bit select of a string parameter selects a character, as it
// does for a string variable, with a constant or a variable index, in
// constant expressions, and for package and overridden parameters. A
// parameter without a type that holds a string literal is still a vector.
package pkg;
  parameter string PS = "pkg";
endpackage

module sub #(parameter string N = "def") (output byte c0, output byte c2);
  assign c0 = N[0];
  assign c2 = N[2];
endmodule

module test;
  parameter string P = "abc";
  localparam string Q = "a\"b\\c";
  parameter U = "abc";

  function automatic int count_b(input int n);
    int c = 0;
    for (int i = 0; i < n; i++) if (P[i] == "b") c++;
    return c;
  endfunction

  localparam int NB = count_b(3);
  localparam byte C1 = P[1];

  genvar g;
  for (g = 0; g < 3; g++) begin : gen
    localparam byte CH = P[g];
  end

  byte a0, a2, d0, d2;
  sub #(.N("xyz")) s1 (a0, a2);
  sub s2 (d0, d2);

  bit failed = 0;
  int i;
  byte b;

  initial begin
    #1;
    if (P[0] !== "a" || P[1] !== "b" || P[2] !== "c") begin
      $display("FAILED: constant select %h %h %h", P[0], P[1], P[2]);
      failed = 1;
    end
    if (P[3] !== 8'h00 || P[-1] !== 8'h00 || P['x] !== 8'h00) begin
      $display("FAILED: out of range select %h %h %h", P[3], P[-1], P['x]);
      failed = 1;
    end
    if ($bits(P[1]) != 8 || $bits(P[i]) != 8) begin
      $display("FAILED: $bits(P[1])=%0d $bits(P[i])=%0d", $bits(P[1]), $bits(P[i]));
      failed = 1;
    end
    for (i = -1; i <= 3; i++) begin
      b = P[i];
      if (b !== ((i >= 0 && i < 3) ? 8'h61 + i : 8'h00)) begin
        $display("FAILED: P[%0d]=%h", i, b);
        failed = 1;
      end
    end
    if (Q[1] !== "\"" || Q[3] !== "\\") begin
      $display("FAILED: escaped characters %h %h", Q[1], Q[3]);
      failed = 1;
    end
    if (NB != 1 || C1 !== "b" || gen[0].CH !== "a" || gen[2].CH !== "c") begin
      $display("FAILED: constant expressions NB=%0d C1=%h CH=%h,%h",
               NB, C1, gen[0].CH, gen[2].CH);
      failed = 1;
    end
    if (pkg::PS[1] !== "k") begin
      $display("FAILED: pkg::PS[1]=%h", pkg::PS[1]);
      failed = 1;
    end
    if (a0 !== "x" || a2 !== "z" || d0 !== "d" || d2 !== "f") begin
      $display("FAILED: module parameter %h %h %h %h", a0, a2, d0, d2);
      failed = 1;
    end
    if (U[1] !== 1'b1 || U[2] !== 1'b0 || $bits(U[1]) != 1) begin
      $display("FAILED: untyped parameter U[1]=%b U[2]=%b", U[1], U[2]);
      failed = 1;
    end
    if (!failed) $display("PASSED");
  end
endmodule
