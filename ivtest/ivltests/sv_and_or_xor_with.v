// Reduction methods and()/or()/xor() with a `with` clause.

module test;

  class C;
    logic [7:0] q[$];
    logic [7:0] d[];
  endclass

  C c;
  logic [7:0] q[$];
  logic [7:0] d[];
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

    if (!failed) $display("PASSED");
  end
endmodule
