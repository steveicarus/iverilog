// Check member selects of parameters of a packed struct type, and of
// elements of arrays of such structs (GitHub issue #1969).

package pkg;
  typedef struct packed { logic [3:0] a; logic [3:0] b; } pair_t;
  localparam pair_t PP = {4'd3, 4'd9};
endpackage

module sub #(parameter pkg::pair_t CFG = {4'd1, 4'd2})
            (output logic [3:0] a, output logic [3:0] b);
  assign a = CFG.a;
  assign b = CFG.b;
endmodule

module test;
  typedef enum logic [1:0] { A, B, C } e_t;
  typedef struct packed { logic signed [3:0] s; e_t e; } in_t;
  typedef struct packed {
    logic [7:0]      hdr;
    in_t             in;
    logic [1:0][3:0] arr;
    logic [11:0]     data;
  } cred_t;

  localparam cred_t P = {8'd8, 4'sd15, B, 8'h5a, 12'd5};
  localparam cred_t [1:0] INIT = {{8'd8, 4'sd1, C, 8'h12, 12'd5},
                                  {8'd3, 4'sd2, A, 8'h34, 12'd7}};
  localparam cred_t T [0:1] = '{'{8'd1, '{4'sd3, B}, 8'h56, 12'd2},
                                '{8'd3, '{-4'sd4, C}, 8'h78, 12'd4}};

  // Constant expressions.
  localparam int H = P.hdr;
  logic [P.hdr-1:0] w8;
  wire [11:0] cw = P.data;

  wire [3:0] sa, sb;
  sub #(.CFG({4'd7, 4'd6})) u1 (sa, sb);

  bit failed = 0;

  task automatic check(input [31:0] got, input [31:0] exp, input string what);
    if (got !== exp) begin
      $display("FAILED: %s = %h, expected %h", what, got, exp);
      failed = 1;
    end
  endtask

  for (genvar c = 0; c < 2; c++) begin : g
    localparam logic [7:0] HC = INIT[c].hdr;
    if (INIT[c].hdr == 8) begin : is8
      initial check(c, 1, "generate if");
    end
    initial check(HC, c ? 8 : 3, "generate localparam");
  end

  e_t ev;
  integer i;

  initial begin
    #1;
    check(P.hdr, 8, "P.hdr");
    check(P.data, 5, "P.data");
    check(P.data[3:0], 5, "P.data[3:0]");
    check(P.hdr[3], 1, "P.hdr[3]");
    check(P.arr[1], 5, "P.arr[1]");
    check(P.in.s, -1, "P.in.s");
    ev = P.in.e;
    check(ev, B, "P.in.e");
    check(H, 8, "H");
    check($bits(w8), 8, "$bits(w8)");
    check($bits(P.in), 6, "$bits(P.in)");
    check(cw, 5, "cw");
    check(INIT[1].hdr, 8, "INIT[1].hdr");
    check(INIT[0].data, 7, "INIT[0].data");
    check(INIT[0].arr[0], 4, "INIT[0].arr[0]");
    check(T[0].hdr, 1, "T[0].hdr");
    check(T[1].in.s, -4, "T[1].in.s");
    check(pkg::PP.a, 3, "pkg::PP.a");
    check(sa, 7, "sub CFG.a");
    check(sb, 6, "sub CFG.b");
    for (i = 0; i < 2; i++) begin
      check(INIT[i].hdr, i ? 8 : 3, "INIT[i].hdr");
      check(INIT[i].data[3:0], i ? 5 : 7, "INIT[i].data[3:0]");
      check(T[i].arr, i ? 8'h78 : 8'h56, "T[i].arr");
    end
    if (!failed)
      $display("PASSED");
  end
endmodule
