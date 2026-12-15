// Check reads and writes of associative arrays with string and integral
// index types and vector, real and string elements (IEEE 1800-2017 7.8).

module test;

  bit failed = 1'b0;

  `define check(val, exp) do \
    if ((val) !== (exp)) begin \
      $display("FAILED(%0d). expected %0h, got %0h", `__LINE__, \
               (exp), (val)); \
      failed = 1'b1; \
    end \
  while (0)

  `define check_s(val, exp) do \
    if ((val) != (exp)) begin \
      $display("FAILED(%0d). expected %s, got %s", `__LINE__, \
               (exp), (val)); \
      failed = 1'b1; \
    end \
  while (0)

  int by_name[string];
  logic [7:0] by_int[int];
  bit [3:0] by_nibble[bit [3:0]];
  real weight[byte];
  string label[longint unsigned];
  string s;

  initial begin
    `check(by_name.num(), 0);
    `check(by_name["none"], 0);

    by_name["b"] = 2;
    by_name["a"] = 1;
    by_name["c"] = 3;
    s = "b";
    by_name[s] += 10;
    `check(by_name.num(), 3);
    `check(by_name.size(), 3);
    `check(by_name["a"], 1);
    `check(by_name[s], 12);
    `check(by_name["c"], 3);
    // A missing entry reads as the default of the element type (7.8.6)
    // and is not added.
    `check(by_name["d"], 0);
    `check(by_name.num(), 3);

    by_int[5] = 8'h55;
    by_int[-3] = 8'hf3;
    by_int[100] = 8'h64;
    by_int[0] = 8'h00;
    by_int[5] = by_int[5] ^ 8'hff;
    `check(by_int.num(), 4);
    `check(by_int[5], 8'haa);
    `check(by_int[-3], 8'hf3);
    `check(by_int[2*50], 8'h64);
    `check(by_int[0], 8'h00);
    `check(by_int[7], 8'hxx);
    // An index with x or z bits reads the default (7.8.6).
    `check(by_int['x], 8'hxx);

    // The index is cast to the index type: 17 and 1 are the same key.
    by_nibble[17] = 4'h9;
    `check(by_nibble[1], 4'h9);
    `check(by_nibble.num(), 1);
    `check(by_nibble[2], 4'h0);

    weight[-1] = 0.5;
    weight[8'sd100] = 2.25;
    `check(weight[-1] == 0.5, 1'b1);
    `check(weight[100] == 2.25, 1'b1);
    `check(weight[3] == 0.0, 1'b1);

    label[64'hffff_ffff_ffff_fff0] = "top";
    label[1] = "one";
    `check_s(label[64'hffff_ffff_ffff_fff0], "top");
    `check_s(label[1], "one");
    `check_s(label[2], "");
    `check(label.num(), 2);

    if (!failed) begin
      $display("PASSED");
    end
  end

endmodule
