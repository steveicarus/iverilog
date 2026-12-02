// Empty queue and darray reductions must use their identity values,
// including when the array is a class property.

module test;

  class C;
    int q[$];
    int d[];
    logic [7:0] q8[$];
    logic [7:0] d8[];
    static int sq[$];
    static int sd[];
  endclass

  C c;
  int q[$];
  int d[];
  int s;
  bit failed = 0;

  `define CHK(val, exp, msg) \
    if ((val) !== (exp)) begin \
      $display("FAILED: %s expected %0d got %0d", msg, exp, val); \
      failed = 1; \
    end

  initial begin
    c = new;
    c.q.delete();
    c.d = new[0];
    c.q8.delete();
    c.d8 = new[0];
    C::sq.delete();
    C::sd = new[0];
    q.delete();
    d = new[0];

    `CHK(c.q.sum(), 0, "instance queue sum");
    `CHK(c.q.product(), 1, "instance queue product");
    `CHK(c.q.and(), -1, "instance queue and");
    `CHK(c.q.or(), 0, "instance queue or");
    `CHK(c.q.xor(), 0, "instance queue xor");
    `CHK(c.d.sum(), 0, "instance darray sum");
    `CHK(c.d.product(), 1, "instance darray product");
    `CHK(c.d.and(), -1, "instance darray and");
    `CHK(c.q8.sum(), 8'h00, "instance 8-bit queue sum");
    `CHK(c.q8.product(), 8'h01, "instance 8-bit queue product");
    `CHK(c.q8.and(), 8'hff, "instance 8-bit queue and");
    `CHK(c.q8[0], 8'hxx, "instance 8-bit empty queue read");
    `CHK(c.d8.and(), 8'hff, "instance 8-bit darray and");
    `CHK(C::sq.sum(), 0, "static queue sum");
    `CHK(C::sd.and(), -1, "static darray and");
    `CHK(q.sum(), 0, "local queue sum");
    `CHK(d.and(), -1, "local darray and");

    c.q = '{4, 7, 2};
    c.d = '{4, 7, 2};
    C::sq = c.q;
    C::sd = c.d;
    q = c.q;
    d = c.d;

    `CHK(c.q.sum(), 13, "nonempty instance queue sum");
    `CHK(c.q.product(), 56, "nonempty instance queue product");
    `CHK(c.q.and(), 0, "nonempty instance queue and");
    `CHK(c.q.or(), 7, "nonempty instance queue or");
    `CHK(c.q.xor(), 1, "nonempty instance queue xor");
    `CHK(c.d.sum(), 13, "nonempty instance darray sum");
    `CHK(C::sq.product(), 56, "nonempty static queue product");
    `CHK(C::sd.xor(), 1, "nonempty static darray xor");
    `CHK(q.sum(), 13, "nonempty local queue sum");
    `CHK(d.and(), 0, "nonempty local darray and");

    if (!failed)
      $display("PASSED");
  end
endmodule
