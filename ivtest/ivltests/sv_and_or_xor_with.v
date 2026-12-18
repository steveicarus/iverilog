// Reduction methods and()/or()/xor() with a `with` clause.

module test;

  class C;
    logic [7:0] q[$];
    logic [7:0] d[];
  endclass

  typedef bit [3:0] nibble_t;
  C c;
  logic [7:0] q[$];
  logic [7:0] d[];
  logic signed [7:0] sq[$];
  logic [15:8] bytes[];
  logic [7:0] r;
  integer failed = 0;

  task check(input logic [7:0] got, input logic [7:0] expected,
             input string msg);
    if (got !== expected) begin
      $display("FAILED: %s expected %02h got %02h", msg, expected, got);
      failed = 1;
    end
  endtask

  initial begin
    q.push_back(8'h0f);
    q.push_back(8'h33);
    d = new[2];
    d[0] = 8'h0f;
    d[1] = 8'h33;
    c = new;
    c.q.push_back(8'h0f);
    c.q.push_back(8'h33);
    c.d = new[2];
    c.d[0] = 8'h0f;
    c.d[1] = 8'h33;

    r = q.and() with (item);  check(r, 8'h03, "local queue and with");
    r = q.or() with (item);   check(r, 8'h3f, "local queue or with");
    r = q.xor() with (item);  check(r, 8'h3c, "local queue xor with");
    r = d.and() with (item);  check(r, 8'h03, "local darray and with");
    r = d.or() with (item);   check(r, 8'h3f, "local darray or with");
    r = d.xor() with (item);  check(r, 8'h3c, "local darray xor with");
    r = c.q.and() with (item); check(r, 8'h03, "prop queue and with");
    r = c.q.or() with (item);  check(r, 8'h3f, "prop queue or with");
    r = c.q.xor() with (item); check(r, 8'h3c, "prop queue xor with");
    r = c.d.and() with (item); check(r, 8'h03, "prop darray and with");
    r = c.d.or() with (item);  check(r, 8'h3f, "prop darray or with");
    r = c.d.xor() with (item); check(r, 8'h3c, "prop darray xor with");

    // A narrower with expression picks a different bit.
    r = q.and() with (item[4]); check(r, 8'h00, "bit4 and with");
    r = q.or() with (item[4]);  check(r, 8'h01, "bit4 or with");
    r = q.xor() with (item[4]); check(r, 8'h01, "bit4 xor with");

    // Same results without the with clause.
    check(q.and(), 8'h03, "local queue and");
    check(q.or(), 8'h3f, "local queue or");
    check(q.xor(), 8'h3c, "local queue xor");

    // A with expression may be wider than the element type.
    if (q.and() with (item + 32'd1) !== 32'h10) begin
      $display("FAILED: wider and with got %h", q.and() with (item + 32'd1));
      failed = 1;
    end
    if (q.xor() with (item & index) !== 32'h1) begin
      $display("FAILED: wider xor with got %h", q.xor() with (item & index));
      failed = 1;
    end
    if (q.sum() with (item + 32'd1) !== 32'h44) begin
      $display("FAILED: wider sum with got %h", q.sum() with (item + 32'd1));
      failed = 1;
    end
    if (q.product() with (item + 32'd1) !== 32'h340) begin
      $display("FAILED: wider product with got %h", q.product() with (item + 32'd1));
      failed = 1;
    end

    q = '{8'hff, 8'h01};
    d[0] = 8'hff;
    d[1] = 8'h01;
    sq = '{-1, 1};
    if ((q.or() with ($signed(item)) < 0) !== 1'b1 ||
        (d.or() with ($signed(item)) < 0) !== 1'b1 ||
        sq.or() with ($unsigned(item)) !== 255) begin
      $display("FAILED: signedness of or with");
      failed = 1;
    end
    if ($bits(q.sum() with (int'(item))) != 32 ||
        $bits(d.sum() with (item + 32'd0)) != 32 ||
        $bits(c.q.sum() with (int'(item))) != 32 ||
        $bits(c.d.product() with (int'(item))) != 32 ||
        $bits(q.sum()) != 8) begin
      $display("FAILED: width of sum with");
      failed = 1;
    end
    if ((q.sum() with (-int'(item)) < 0) !== 1'b1 ||
        (d.sum() with (-int'(item)) < 0) !== 1'b1) begin
      $display("FAILED: signedness of wider sum with");
      failed = 1;
    end

    // Only the two-state cast clears the unknown bits.
    q = '{8'h0f, 8'b0000_xxx1};
    if (q.sum() with (nibble_t'(item)) !== 0 ||
        q.xor() with (item[3:0]) !== 4'bxxx0 ||
        c.d.product() with (item[3:0]) !== 13) begin
      $display("FAILED: narrow sum, xor or product");
      failed = 1;
    end
    if ($bits(q.and() with (item[3:0])) != 4 ||
        $bits(d.or() with (item[3:0])) != 4 ||
        $bits(c.q.xor() with (item[3:0])) != 4) begin
      $display("FAILED: narrow bitwise reduction width");
      failed = 1;
    end
    q = '{8'h70, 8'h10};
    if ((q.sum() with ($signed(item[7:4])) < 0) !== 1'b1) begin
      $display("FAILED: signed high nibble sum");
      failed = 1;
    end

    bytes = '{8'h81, 8'h42};
    r = bytes.or() with (item[15:12]);
    check(r, 8'h0c, "high nibble with nonzero bounds");

    if (!failed) $display("PASSED");
  end
endmodule
