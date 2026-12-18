// Regression: dynamic array sum() reduction with expression.

module top;

  bit failed = 0;

  `define CHK(cond)     if (!(cond)) begin       $display("FAILED line %0d", `__LINE__);       failed = 1;     end

  int a[];
  int s;

  initial begin
    a = '{10, -3, 5};

    s = a.sum() with (item > 0);
    `CHK(s === 2);

    s = a.sum() with (item + 1);
    `CHK(s === 15);

    s = a.sum() with (item * index);
    `CHK(s === 7);

    begin : nested_index
      int pair[2];
      pair = '{1, 2};
      s = a.sum() with (pair.sum() with (item * index));
      `CHK(s === 9);
    end

    begin : declared_index
      int index;
      index = 2;
      s = a.sum() with (item * index);
      `CHK(s === 24);
    end

    if (!failed)
      $display("PASSED");
  end
endmodule
