// Check the diagnostics for unsupported or invalid assignments in an
// expression.

module test;
  wire w;
  int a;
  int arr[2];
  logic [7:0] v;

  assign w = (a = 1);

  initial begin
    a = (w = 1);
    a = (v[0] = 1);
    a = (v[3:0] = 1);
    a = (arr[0] = 1);
  end
endmodule