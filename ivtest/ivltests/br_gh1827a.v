// GitHub issue #1827: A variable of a package can be assigned through its
// package qualified name. The variables of the module that have the same names
// must not change.

package pkg;
  typedef struct packed {
    logic [3:0] hi;
    logic [3:0] lo;
  } pair_t;

  int count;
  logic [7:0] data;
  logic flag;
  int words[4];
  pair_t pair;
endpackage

module test;

  bit failed = 1'b0;

  int count = -1;
  logic [7:0] data = 8'hee;
  int idx;

`define check(val, exp) do \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d). '%s' expected %h, got %h", `__LINE__, \
               `"val`", exp, val); \
      failed = 1'b1; \
    end \
  while (0)

  task set_seven(output int value);
    value = 7;
  endtask

  initial begin
    pkg::count = 3;
    `check(pkg::count, 3);
    pkg::count += 4;
    `check(pkg::count, 7);
    pkg::count++;
    `check(pkg::count, 8);
    --pkg::count;
    `check(pkg::count, 7);

    pkg::count <= 9;
    `check(pkg::count, 7);
    #1 `check(pkg::count, 9);

    pkg::data = 8'h00;
    pkg::data[7:4] = 4'ha;
    pkg::data[0] = 1'b1;
    `check(pkg::data, 8'ha1);

    idx = 2;
    pkg::words[idx] = 5;
    pkg::words[idx + 1] = pkg::words[idx] + 1;
    `check(pkg::words[2], 5);
    `check(pkg::words[3], 6);

    pkg::pair = 8'h12;
    pkg::pair.hi = 4'hf;
    `check(pkg::pair, 8'hf2);

    {pkg::flag, pkg::data} = 9'h155;
    `check(pkg::flag, 1'b1);
    `check(pkg::data, 8'h55);

    force pkg::data = 8'h77;
    pkg::data = 8'h11;
    `check(pkg::data, 8'h77);
    release pkg::data;
    pkg::data = 8'h22;
    `check(pkg::data, 8'h22);

    set_seven(pkg::count);
    `check(pkg::count, 7);

    idx = 0;
    for (pkg::count = 1; pkg::count < 5; pkg::count++) begin
      idx += pkg::count;
    end
    `check(pkg::count, 5);
    `check(idx, 10);

    `check(count, -1);
    `check(data, 8'hee);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
