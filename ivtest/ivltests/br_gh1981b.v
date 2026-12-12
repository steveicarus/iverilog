// Check that continuous assignments from elements of an initialized unpacked
// array in a module instance declared later see the initializer, for a
// constant and a variable index (issue #1981).

module holder;
  logic [3:0] arr [0:1] = '{4'h6, 4'h7};
  real        r   [0:1] = '{1.5, 2.5};
endmodule

module test;

integer i = 1;

wire [3:0] from_h0 = h.arr[0];
wire [3:0] from_hv = h.arr[i];
wire real  from_hr = h.r[i];

holder h();

reg failed = 0;

initial begin
  #1;
  if (from_h0 !== 4'h6) begin
    $display("FAILED: from_h0 = %b, expected 0110", from_h0);
    failed = 1;
  end
  if (from_hv !== 4'h7) begin
    $display("FAILED: from_hv = %b, expected 0111", from_hv);
    failed = 1;
  end
  if (from_hr != 2.5) begin
    $display("FAILED: from_hr = %f, expected 2.5", from_hr);
    failed = 1;
  end

  i = 0;
  #1;
  if (from_hv !== 4'h6) begin
    $display("FAILED: from_hv later = %b, expected 0110", from_hv);
    failed = 1;
  end

  if (!failed)
    $display("PASSED");
end

endmodule
