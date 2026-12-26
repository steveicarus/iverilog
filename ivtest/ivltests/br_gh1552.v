// Check that reading a fixed-size unpacked array with an out-of-bounds or
// undefined index gives 0 for a 2-state array and X for a 4-state array.

module test;
  typedef struct packed { bit [3:0] hi; bit [3:0] lo; } pair_t;

  int          i_arr [0:3];
  byte         b_arr [3:0];
  bit [6:0]    v_arr [1:4];
  bit [99:0]   w_arr [0:3];
  int          m_arr [0:1][0:2];
  pair_t       p_arr [0:3];
  logic [7:0]  l_arr [0:3];
  integer      n_arr [0:3];

  bit [7:0]    src [0:3];
  wire bit [7:0] net_arr [0:3];
  wire [7:0]   net4_arr [0:3];
  for (genvar g = 0; g < 4; g = g + 1) begin : gen
    assign net_arr[g] = src[g];
    assign net4_arr[g] = src[g];
  end

  integer idx;
  wire [31:0] i_wire = i_arr[idx];
  wire [7:0]  l_wire = l_arr[idx];

  bit failed = 1'b0;

  `define check(val, exp) \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d): idx=%0d got %h, expected %h", `__LINE__, idx, val, exp); \
      failed = 1'b1; \
    end

  // The storage of an automatic array is handled separately.
  task automatic check_auto(input integer k);
    int a_arr [0:3];
    logic [7:0] al_arr [0:3];
    foreach (a_arr[j]) a_arr[j] = -1;
    foreach (al_arr[j]) al_arr[j] = 8'hff;
    `check(a_arr[k], 32'd0)
    `check(al_arr[k], 8'hxx)
  endtask

  task check_bad;
    #1;
    `check(i_arr[idx], 32'd0)
    `check(b_arr[idx], 8'd0)
    `check(v_arr[idx], 7'd0)
    `check(w_arr[idx], 100'd0)
    `check(m_arr[idx][0], 32'd0)
    `check(p_arr[idx], 8'd0)
    `check(p_arr[idx].hi, 4'd0)
    `check(i_arr[idx][3:0], 4'd0)
    `check(net_arr[idx], 8'd0)
    `check(i_wire, 32'd0)
    `check(l_arr[idx], 8'hxx)
    `check(n_arr[idx], 32'hxxxxxxxx)
    `check(net4_arr[idx], 8'hxx)
    `check(l_wire, 8'hxx)
    check_auto(idx);
  endtask

  initial begin
    for (int j = 0; j < 4; j = j + 1) begin
      i_arr[j] = -1;
      b_arr[j] = -1;
      v_arr[j+1] = '1;
      w_arr[j] = '1;
      p_arr[j] = '1;
      l_arr[j] = '1;
      n_arr[j] = -1;
      src[j] = '1;
    end
    foreach (m_arr[j,k]) m_arr[j][k] = -1;

    // The index is a variable.
    idx = 7;   check_bad;
    idx = -1;  check_bad;
    idx = 'bx; check_bad;

    // Valid words must not change.
    idx = 1; #1;
    `check(i_arr[idx], 32'hffffffff)
    `check(net_arr[idx], 8'hff)
    `check(i_wire, 32'hffffffff)

    // The index is a constant.
    `check(i_arr[4], 32'd0)
    `check(i_arr[-1], 32'd0)
    `check(i_arr['bx], 32'd0)
    `check(v_arr[0], 7'd0)
    `check(m_arr[2][0], 32'd0)
    `check(p_arr[4].lo, 4'd0)
    `check(p_arr['bx].lo, 4'd0)
    `check(l_arr[4], 8'hxx)
    `check(l_arr['bx], 8'hxx)

    // The default value keeps the sign of the word.
    `check((i_arr[4] > -1), 1'b1)

    if (!failed) $display("PASSED");
  end
endmodule
